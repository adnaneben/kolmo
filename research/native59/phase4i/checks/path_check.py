"""Run one predeclared stock path cohort or audit the fixed evidence."""
# SPDX-License-Identifier: Apache-2.0
import ctypes as ct
from collections import defaultdict
import hashlib
import json
import os
from pathlib import Path
import subprocess as sp
import sys

import workloads as w
here = Path(__file__).resolve().parent
base = here.parents[3]
h = here.parents[1]/'phase4h'
sys.path[:0] = [str(h/'a'),str(h/'path')]
from control import check, digest, layout
from build import PINS, CC, FLAGS, ENV
import paths as fd

def compile_tools(stock, tmp):
    info={}
    for pin in w.pins:
        src=stock/pin
        check((src/'.commit').read_text().strip()==PINS[pin], 'pin')
        lib=src/'build/libkolmo.a'
        dst=tmp/(pin+'.dylib')
        args=[CC,*FLAGS,'-dynamiclib','-I'+str(src/'src'),str(here/'range.c'),str(lib),
              '-lpthread','-lm','-o',str(dst)]
        sp.run(args,env=ENV,check=True)
        info[pin]=dict(pin=PINS[pin],lib=digest(lib.read_bytes()),bridge=digest(dst.read_bytes()),
                       command=[v.replace(str(stock),'$STOCK').replace(str(tmp),'$OUT').replace(str(base),'$ROOT') for v in args])
    fd.prepare(tmp,stock,True)
    info['fd']=json.loads((tmp/'binaries.json').read_text())
    print(json.dumps(info,sort_keys=True,indent=2))

def bind(path):
    p,s,i=ct.c_void_p,ct.c_size_t,ct.c_int
    a=ct.CDLL(str(path))
    for fn,sig in ((a.pack_buffer,[p,s,p,s,i,i]),(a.read_buffer,[p,s,p,s,i]),
                   (a.slice_buffer,[p,s,s,s,p,i])):
        fn.argtypes=sig
        fn.restype=ct.c_int64
    a.trim_buffers.restype=None
    check(a.setup()==0,'setup')
    return a

def source(path,key,n):
    if path in ('batch','tar'):
        members,tar=w.batch()
        return tar if path=='tar' else dict(members)[key]
    return w.records(n)

def buffer_job(libs,pin,raw,level,t,out):
    n=len(raw)
    a=libs[pin]
    cap=2*n+4096
    wire=ct.create_string_buffer(cap)
    z=a.pack_buffer(raw,n,wire,cap,level,t)
    out.update(cap=cap,size=z)
    check(0<z<=cap,'pack refused')
    frame=wire[:z]
    del wire
    info=layout(frame,n)
    out.update(wire=digest(frame),blocks=len(info['blocks']),route=info['route'],ranges=[])
    for name,l in libs.items():
        dst=ct.create_string_buffer(n+1)
        got=l.read_buffer(frame,z,dst,n,t)
        out['readers'][name]=digest(dst[:got]) if got>=0 else got
        check(got==n and dst[:got]==raw and dst[n]==b'\0','read '+name)
        del dst
        l.trim_buffers()
    for off,length in [(0,1),(n,1),(n+1,1)]+[(k-1,3) for k in (4096,65536,1048576) if n>k]:
        dst=ct.create_string_buffer(length+1)
        got=a.slice_buffer(frame,z,off,length,dst,t)
        out['ranges'].append([off,length,got])
        if off>n:
            check(got==-16,'past EOF')
        else:
            want=raw[off:off+length]
            check(got==len(want) and dst[:got]==want and dst[length]==b'\0','range')
    a.trim_buffers()

def fd_job(tmp,pin,raw,path,out):
    n=len(raw)
    rc,frame=fd.call(tmp,pin,path,1,True,raw)
    check(rc==len(frame)>0,'fd encode')
    out.update(size=rc,wire=digest(frame))
    if path=='pipe':
        segs=fd.inspect_stream(frame,n)
        out.update(segments=segs,wrapper=20+8*len(segs))
        short,y=fd.call(tmp,pin,path,1,False,frame,limit=n-1)
        out.update(short=short,leaked_prefix=len(y),prefix_sha=digest(y))
        check(short<0 and raw[:len(y)]==y,'short limit')
    else:
        info=layout(frame,n)
        out.update(blocks=len(info['blocks']),route=info['route'])
    for reader in w.pins:
        got,y=fd.call(tmp,reader,path,1,False,frame,limit=n if path=='pipe' else 0)
        out['readers'][reader]=digest(y) if got>=0 else got
        check(got==n and y==raw,'reader '+reader)

def run(tmp,arm,group):
    libs={k:bind(tmp/(k+'.dylib')) for k in w.pins}
    for pin,path,key,level,t,n in w.plan():
        if arm!=pin or group!=('large' if n>=16*w.M else 'small'):
            continue
        raw=source(path,key,n)
        out=dict(system=pin,path=path,key=key,level=level,t=t,n=n,source=digest(raw),
                 workers=None,memory=1<<30,readers={})
        try:
            check(n==len(raw),'generator')
            if path in ('file','pipe'):
                fd_job(tmp,pin,raw,path,out)
            else:
                buffer_job(libs,pin,raw,level,t,out)
            out['stage']='valid'
        except Exception as exc:
            out.update(stage='failed',error=str(exc))
        print(json.dumps(out,sort_keys=True,separators=(',',':')),flush=True)
        del raw

def audit(folder):
    rows=[json.loads(x) for x in (folder/'paths.jsonl').read_text().splitlines()]
    expected=list(w.plan())
    check(len(expected)==len(rows),'missing')
    byid={(x['system'],x['path'],x['key'],x['level'],x['t'],x['n']):x for x in rows}
    check(set(byid)==set(expected),'identity')
    results={}
    seen={}
    for pin,path,key,level,t,n in expected:
        r=byid[pin,path,key,level,t,n]
        check(r['stage']=='valid',r)
        check(set(r['readers'])==set(w.pins) and set(r['readers'].values())=={r['source']},r)
        check(len(bytes.fromhex(r['wire']))==32 and len(bytes.fromhex(r['source']))==32 and r['size']>0,r)
        check(seen.setdefault((path,key),r['source'])==r['source'],r)
        check(r['wire']==byid[pin,path,key,level,1,n]['wire'],'thread difference')
        if n>64*w.M:
            check(r['blocks']>1,'S3 single block')
        if path=='pipe':
            check(r['short']==-7 and r['leaked_prefix']==2*w.M and
                  r['wrapper']+sum(x['stored'] for x in r['segments'])==r['size'],r)
        if 'ranges' in r:
            for off,k,got in r['ranges']:
                check(got==(-16 if off>n else min(k,n-off)),r)
        group=results.setdefault(pin,defaultdict(int))
        group[path+'_in']+=n
        group[path+'_out']+=r['size']
        group['range_calls']+=len(r.get('ranges',[]))
        group['rows']+=1
        group['team_checks']+=(t!=1)
    print(json.dumps(results,sort_keys=True,indent=2))

if __name__=='__main__':
    if sys.argv[1]=='build':
        compile_tools(Path(sys.argv[2]),Path(sys.argv[3]))
    elif sys.argv[1]=='run':
        run(Path(sys.argv[2]),*sys.argv[3:])
    elif sys.argv[1]=='audit':
        audit(Path(sys.argv[2]))
    else:
        raise SystemExit(2)
