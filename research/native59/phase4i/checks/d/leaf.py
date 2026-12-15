"""Four paid MED plane diagnostics, independent scalar reconstruction."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import os
import subprocess
import sys

import cases
from build import sha
from probe import line,invoke,load
from reference import med,read

def row(tmp,name):
    raw=cases.generate(name)
    w=256 if name=='gate' else 331
    offset=256 if name=='gate' else 64
    src=raw[offset:]
    data=med(src,w)
    n=len(data)
    env={k:v for k,v in os.environ.items() if not k.startswith(('KOLMO_','D_'))}
    frames=[]
    for program in ['dri','san']:
        cmd=[str(tmp/program),str(w),str(n)]
        result=subprocess.run(cmd,input=data,capture_output=True,env=env)
        if result.returncode or result.stderr:
            raise RuntimeError((result.returncode,result.stderr[-500:]))
        frames.append(result.stdout)
    z=frames[0]
    assert z==frames[1]
    decoded=read(z,n,w)
    assert decoded==data
    restored=raw[:offset]+med(decoded,w,True)
    assert restored==raw
    obs=dict(type=name,source=sha(raw),restored=sha(restored),raw=len(raw),stride=w,
             offset=offset,residual=sha(data),decoded=sha(decoded),n=n,wire=sha(z),
             archive=len(z),header=17,raw_escape=z[16]==0,controls={})
    for codec,exe in [(14,tmp/'M/trace'),(18,tmp/'M/clean')]:
        cell=dict(block=0,threads=1,mode='plain',level=9)
        rc,frame,_=invoke(exe,data,cell,codec=codec)
        if rc>0:
            assert rc==len(frame)
            rc2,out,_=invoke(exe,data,cell,codec=codec,decode=frame)
            assert rc2==0 and out==data
            info=dict(size=rc,wire=sha(frame),restored=sha(out))
        else:
            assert not frame and (codec,rc) in ((14,0),(18,-3))
            info=dict(size=0,refusal=rc)
        info['delta']=len(z)-(rc if 0<rc<n else n)
        obs['controls'][str(codec)]=info
    return obs

def run(tmp,out):
    dest=out/'leaf.jsonl'
    done={x['type'] for x in load(dest)} if dest.exists() else set()
    with dest.open('a') as f:
        for k in cases.LEAVES:
            if k in done:
                continue
            try:
                r=row(tmp,k)
            except Exception as e:
                with (out/'failures.jsonl').open('a') as bad:
                    bad.write(line(dict(id='DRI1.'+k,error=repr(e))))
                raise
            print(k,r['archive'],r['controls'])
            f.write(line(r))
            f.flush()

if __name__=='__main__':
    assert __debug__
    run(*map(Path,sys.argv[1:]))
