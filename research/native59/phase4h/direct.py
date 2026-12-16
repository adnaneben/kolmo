# SPDX-License-Identifier: Apache-2.0
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/direct.py: refusing python -O; its checks are assert statements')
from importlib import import_module
import json
from pathlib import Path
from subprocess import check_output
import sys
from hashlib import sha256
import panel
import identity
# D160-1 (2026-12-16): every row records `exe`, the SHA-256 of the binaries that made it, and an
# existing row is reused only when they match (identity.py). Committed evidence predates this.


def sha(x):
    return sha256(x).hexdigest()


def run(d,k,keys):
    decode = import_module(k+'.ref').decode
    for key in keys:
        seed,x=panel.generate(key)
        n=len(x)
        args=[k,str(n)]
        opt,portable=[d/v/'trial' for v in ('opt','portable')]
        path=d/(key+'.'+k+'.direct')
        exe=identity.identity(d,[opt,portable])
        if identity.reuse(path.with_suffix('.result'),exe):
            continue
        z=check_output([opt,*args,'0'],input=x)
        other=check_output([portable,*args,'0'],input=x)
        assert z==other
        cost={}
        if z:
            y=check_output([portable,*args,str(len(z))],input=z)
            w=check_output([opt,*args,str(len(other))],input=other)
            verify=decode(z,n,cost) if k in 'ej' else decode(z,n)
            assert x==y==w==verify and sha(x)==sha(y)==sha(w)==sha(verify)
            path.write_bytes(z)
            if k=='b':
                cost=dict(prefix=32,primary_and_samples=24*((n+262143)//262144))
                cost['rank_run_flags_and_flush']=8*len(z)-sum(cost.values())
            if k=='c':
                i=10
                for _ in range(4):
                    count=int.from_bytes(z[i:i+2],'little')
                    i+=2
                    for j in range(count):
                        i+=1
                        if j+1<count:
                            while z[i]&128:
                                i+=1
                            i+=1
                cost=dict(header=80,tables=8*(i-10),states=32*z[5],symbols=8*(len(z)-i-4*z[5]))
            if k=='d':
                cost=dict(length=32,arithmetic=8*(len(z)-10),flush=48)
            assert sum(cost.values())==8*len(z) and min(cost.values())>=0, (key,k,cost,len(z))
        info=dict(key=key,arm=k,seed=seed,source=sha(x),n=n,cap=2*n+4096,
                  size=len(z) or None,wire=sha(z) if z else None,restored=sha(y) if z else None,
                  bits=cost,portable_equal=True,reference=bool(z),exe=exe)
        path.with_suffix('.result').write_text(json.dumps(info,sort_keys=True)+'\n')
        print(k,key,len(z) or 'decline',flush=True)


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    for k in sys.argv[2]:
        run(Path(sys.argv[1]),k,sys.argv[4:] or getattr(panel,sys.argv[3]))
