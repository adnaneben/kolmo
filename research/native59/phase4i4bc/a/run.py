"""Untimed, resumable generation by exposed diagnostic key only."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/a/run.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import sys, json, ctypes as c, struct, functools, os
from panel import BASE, FORCED, MODE, shape, generate, conditions
from inverse import restore
D=Path(__file__).resolve().parent
H=D.parents[1]/'phase4i'
sys.path.insert(0,str(H))
from lab import load, control, sha, unpack, taps, buf, readbuf
N,P,I=c.c_size_t,c.c_void_p,c.c_int
LIMIT=1<<30

def setup(d,t):
    prev=json.loads((H/'evidence/builds.json').read_text())
    libs={}
    for p in BASE:
        lib=d/(p+'-clean')
        assert sha(lib.read_bytes())==prev[p]['clean']['sha']
        libs[p]=load(lib)
    for p in ('native','scalar'):
        assert sha((t/p).read_bytes())==json.loads((t/(p+'.json')).read_text())['sha']
        a=load(t/p)
        a.a_select.argtypes=[I,I]
        a.a_select.restype=None
        a.a_force.argtypes=[I,P,N,N,I,N,P,N]
        a.a_force.restype=N
        a.kolmo_crc32c.argtypes=[c.c_uint32,P,N]
        a.kolmo_crc32c.restype=c.c_uint32
        libs[p]=a
    return libs

def public_control(a,f):
    h=bytearray(b'CZN1'+f[4:])
    crc=a.kolmo_crc32c(0,bytes(h[:28]+h[32:48]),44)
    struct.pack_into('<I',h,28,crc)
    return bytes(h)

def trial(t,libs,info,x,role,level,team):
    force=level==0
    n=len(x)
    cap=2*n+4096
    stamp=f"{info['key']}-{role}-{level}-{team}"
    path=t/(stamp+'.wire')
    result=t/(stamp+'.json')
    scalar=role.startswith('S')
    pin=role if role in BASE else ('scalar' if scalar else 'native')
    a=libs[pin]
    if role in MODE:
        a.a_select(MODE[role],int(scalar))
    event=t/(stamp+'.events')
    # On an audit failure keep the original bytes, never repeat that encode.
    if not path.exists():
        with (t/'started').open('a') as f:
            f.write(stamp+'\n')
        out=buf(cap)
        if force:
            z=a.a_force(MODE[role],x,n,info['w']*info['c'],info['c'],info['head'],out,cap)
        else:
            z=a.i4_encode(x,n,out,cap,level,team,LIMIT,0,0)
        assert 0<z<=cap,(stamp,z)
        wire=readbuf(out,z)
        event.write_text(json.dumps(taps(a) if pin=='native' and not force else ([],None)))
        path.write_bytes(wire)
    f=path.read_bytes()
    z=len(f)
    events,workers=json.loads(event.read_text())
    assert f[:4]==(b'CZN1' if role in BASE else b'KA41')
    assert int.from_bytes(f[20:24],'little')==1
    decl=a.i4_decl(f,z)
    assert a.i4_size(f,z)==z and 0<decl<=LIMIT,(stamp,decl)
    readers={}
    for label,other in libs.items():
        rc,y=unpack(other,f,n,team,LIMIT)
        if (role in BASE)==(label in BASE):
            assert rc==n and y==x,(stamp,label,rc,n)
        else:
            assert rc<0,(stamp,label,rc)
        readers[label]=rc
    ispriv=f[44]==12 and f[52:54]==b'GA'
    translated=b'CZN1'+f[4:52]+(b'G\1'+f[54:] if ispriv else f[52:])
    layout=control.layout(translated,n)
    b=layout['blocks'][0]
    p=b['coded_offset']
    graph=sha(f[p:]) if b['codec']==12 else None
    if force:
        assert b['codec'] in (12,0)
        if role=='Z14':
            pub=public_control(a,f)
            for src in BASE:
                rc,y=unpack(libs[src],pub,n,team,LIMIT)
                assert rc==n and y==x,(stamp,src,'public control',rc)
                readers['public-'+src]=rc
        if scalar:
            assert f==(t/(stamp.replace('-S','-A')+'.wire')).read_bytes()
        if ispriv and not scalar:
            assert restore(f[p:])==x
            readers['reference']=n
    if ispriv:
        assert f[45]==0 and p==52 and b['ops']==[6] and b['leaves'][0]['codec']==MODE[role]
        if not force:
            orig=(t/f"{info['key']}-{role}-0-1.wire").read_bytes()
            assert f[p:]==orig[52:]
        # Exact final endpoint, dedicated program and frame integrity
        # must all be enforced before reconstructed output is accepted.
        for off in (p+1,p+3,b['leaves'][0]['coded_offset']+b['leaves'][0]['coded_bytes']-1,len(f)-1):
            bad=f[:off]+bytes([f[off]^1])+f[off+1:]
            assert unpack(a,bad,n,team,LIMIT)[0]<0,(stamp,'mutant',off)
    under=unpack(a,f,n,team,decl-1)[0]
    assert under<0,(stamp,'declaration',decl,under)
    assert unpack(a,f,n,team,decl)[1]==x
    trials=[e for e in events if e['codec']!='31']
    kimg=[e for e in events if e['codec']=='31']
    assert len(trials)<=1 and len(kimg)<=1
    if trials:
        assert trials[0]['codec']==str(810+MODE[role])
    item=dict(key=info['key'],n=n,role=role,level=level,team=team,source=sha(x),bytes=z,
              wire=sha(f),readers=readers,restored=sha(x),declared=decl,short=under,
              codec=b['codec'],flag=b['tflag'],graph=graph,private=ispriv,
              ops=b.get('ops',[]),leaves=[[v['codec'],v['coded_bytes']] for v in b.get('leaves',[])],
              workers=workers,kimg=kimg,offer=trials)
    result.write_text(json.dumps(item,separators=(',',':'),sort_keys=True)+'\n')
    return item

def run(d,t,keys):
    libs=setup(d,t)
    if not __debug__:
        raise SystemExit('assertions required')
    assert not [k for k in os.environ if k.startswith('KOLMO_')]
    for key in keys:
        info=shape(key)
        x=generate(key)
        for role,level,team in [*((r,0,1) for r in FORCED),*conditions(key)]:
            dest=t/f'{key}-{role}-{level}-{team}.json'
            if dest.exists():continue
            r=trial(t,libs,info,x,role,level,team)
            print(key,role,level,team,r['codec'],r['private'],r['bytes'],flush=True)
if __name__=='__main__':
    run(Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[3:])
