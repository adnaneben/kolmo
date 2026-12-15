"""B development-only primitive trial. Run in empty scratch via the guard."""
# SPDX-License-Identifier: Apache-2.0
import ctypes as ct
import hashlib
import json
import platform
import subprocess
import sys
from pathlib import Path
from data import cases,tiny

HERE=Path(__file__).resolve().parent
I=HERE.parents[1]/'phase4i'
H=I.parent/'phase4h'
CONTROL=['M-clean','R-clean','R0-clean','B','E0','E1']
ARMS=['TC0','TC1','18M','18R','18R0','KLZMA8','B','E0','E1','J']
P,N,D,L=ct.c_void_p,ct.c_size_t,ct.c_int,ct.c_int64

def sha(x):
    return hashlib.sha256(x).hexdigest()

def line(r):
    return json.dumps(r,sort_keys=True,separators=(',',':'))+'\n'

def dump(p,records):
    p.write_text(''.join(map(line,records)))

def control_identity():
    data=json.loads((I/'evidence/builds.json').read_text())
    return {name:(data['direct'][name] if '-' not in name else data[name.split('-')[0]]['clean'])['sha']
            for name in CONTROL}

def compile_all(d,old):
    assert not (d/'build.json').exists()
    d.mkdir(exist_ok=True)
    inputs={'tc.c':HERE/'tc.c','tc.h':HERE/'tc.h','j.c':H/'j/j.c'}
    build=dict(platform=platform.machine(),compiler=subprocess.check_output(['cc','--version']).decode(),
               sources={k:sha(v.read_bytes()) for k,v in inputs.items()},controls=control_identity(),
               compiled={})
    for name,h in build['controls'].items():
        assert sha((old/name).read_bytes())==h,name
    for name,flags in [('TC',['-O3','-mcpu=native']),
                       ('TC-scalar',['-O2','-fno-vectorize','-fno-slp-vectorize']),
                       ('J',['-O3','-mcpu=native'])]:
        origin=inputs['j.c' if name=='J' else 'tc.c']
        args=['cc','-std=c11','-Wall','-Wextra','-Werror','-ffp-contract=off','-dynamiclib',
              '-fPIC',*flags,str(origin),'-o',str(d/name)]
        subprocess.run(args, check=True)
        build['compiled'][name]=dict(command=' '.join(args).replace(str(I.parent),'$research').replace(str(d),'$scratch'),
                                    sha=sha((d/name).read_bytes()))
    (d/'build.json').write_text(json.dumps(build,indent=2,sort_keys=True)+'\n')

def func(lib,name,restype,*args):
    f=getattr(lib,name)
    f.argtypes=args
    f.restype=restype
    return f

def tc_lib(d,scalar=False):
    lib=ct.CDLL(str(d/('TC-scalar' if scalar else 'TC')))
    return func(lib,'tc_enc',N,P,N,P,N,D),func(lib,'tc_dec',D,P,N,P,N)

def tc_case(pair,raw,mode,limit):
    encode,decode=pair
    zbuf=ct.create_string_buffer(limit+8)
    z=encode(raw,len(raw),zbuf,limit,mode)
    assert 0<z<=limit and zbuf[limit:]==bytes(8)
    wire=zbuf[:z]
    obuf=ct.create_string_buffer(len(raw)+8)
    assert decode(wire,z,obuf,len(raw))==0 and obuf[:]==raw+bytes(8)
    assert all(decode(bad,len(bad),obuf,len(raw)) for bad in (wire+b'X',wire[:-1],b'X'+wire[1:]))
    assert obuf[len(raw):]==bytes(8)
    return wire

def receipt(key,raw,arm,wire,rc):
    return dict(id=key,n=len(raw),raw=sha(raw),arm=arm,cap=2*len(raw)+4096,
                rc=rc,wire=sha(wire) if wire else None,restored=sha(raw) if wire else None,
                charge=min(len(wire),len(raw)) if wire else len(raw))

def generate_tc(d):
    a=tc_lib(d)
    b=tc_lib(d,True)
    with (d/'vectors.jsonl').open('x') as vectors, (d/'tc.jsonl').open('x') as rows:
        for group,it in [('tiny',tiny()),('panel',cases())]:
            for key,raw in it:
                for mode in ([1] if group=='tiny' else [0,1]):
                    n=len(raw)
                    wire=tc_case(a,raw,mode,2*n+4096)
                    z=len(wire)
                    if group=='tiny':
                        test=ct.create_string_buffer(z+7)
                        assert a[0](raw,n,test,z-1,1)==0 and test[z-1:]==bytes(8)
                    else:
                        assert tc_case(b,raw,mode,z)==wire
                        rows.write(line(receipt(key,raw,'TC'+str(mode),wire,z)))
                        rows.flush()
                    vectors.write(line(dict(id=key,n=n,raw=sha(raw),wire=wire.hex(),mode=mode,group=group)))
                    vectors.flush()

def control(d,old):
    import importlib.util
    build=json.loads((d/'build.json').read_text())
    libs={}
    readers={}
    for name,h in {**build['controls'],'J':build['compiled']['J']['sha']}.items():
        p=(d if name=='J' else old)/name
        assert sha(p.read_bytes())==h
        lib=ct.CDLL(str(p))
        if name.endswith('-clean'):
            func(lib,'kolmo_set_gpu',D,D)(0)
            libs[name[:-6]]=func(lib,'i4_direct',L,D,D,P,N,P,N,D)
        else:
            tag=name[0].lower()
            libs[name]=(func(lib,'h4'+tag+'_enc',N,P,N,P,N),func(lib,'h4'+tag+'_dec',D,P,N,P,N))
            spec=importlib.util.spec_from_file_location('ref'+tag,H/tag/'ref.py')
            ref=importlib.util.module_from_spec(spec)
            spec.loader.exec_module(ref)
            readers[name]=ref.decode
    with (d/'control.jsonl').open('x') as rows:
        for key,raw in cases():
            n=len(raw)
            cap=2*n+4096
            for arm in ARMS[2:]:
                out=ct.create_string_buffer(cap+8)
                if arm in readers:
                    rc=libs[arm][0](raw,n,out,cap)
                else:
                    code,pin=(24,'M') if arm=='KLZMA8' else (18,arm[2:])
                    rc=libs[pin](code,1,raw,n,out,cap,1)
                assert (rc in (0,-3) or 0<rc<=cap) and out[cap:]==bytes(8),(key,arm,rc)
                wire=out[:max(rc,0)]
                if rc>0:
                    if arm in readers:
                        decoded=ct.create_string_buffer(n+8)
                        assert libs[arm][1](wire,rc,decoded,n)==0 and decoded[:]==raw+bytes(8)
                        assert readers[arm](wire,n)==raw
                    else:
                        for reader in ('M','R','R0'):
                            decoded=ct.create_string_buffer(n+8)
                            assert libs[reader](code,0,wire,rc,decoded,n,1)==0 and decoded[:]==raw+bytes(8)
                rows.write(line(receipt(key,raw,arm,wire,rc)))
                rows.flush()

if __name__=='__main__':
    if not __debug__: raise RuntimeError('assertions required')
    mode=sys.argv[1]
    d=Path(sys.argv[2]).resolve()
    if mode=='build':
        compile_all(d,Path(sys.argv[3]).resolve())
    elif mode=='tc':
        generate_tc(d)
    elif mode=='control':
        control(d,Path(sys.argv[3]).resolve())
    else:
        raise ValueError(mode)
