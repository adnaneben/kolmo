"""Supplemental development-only stock controls, adapting the prior 4I range cuts."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/e/path/panel.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import json,sys,hashlib
import recipes
D=Path(__file__).resolve().parent
base=D.parents[2]/'phase4i'/'checks'
if hashlib.sha256((base/'path_check.py').read_bytes()).hexdigest()!='b985aebbb71c23c6da4ce5c706818ce7f2321be541cacdef687c044d582ea685':
    raise RuntimeError('changed stock control harness')
sys.path.insert(0,str(base))
import path_check as p
def run(tmp,arm,kind,group):
    libs={x:p.bind(tmp/(x+'.dylib')) for x in recipes.pins}
    for pin,path,key,level,t,n in recipes.plan():
        if arm!=pin or key!=kind or group!=('large' if n>64*recipes.M else 'small'):continue
        raw=recipes.make(kind,n)
        out=dict(system=arm,path=path,key=kind,level=level,t=t,n=n,source=p.digest(raw),
            workers=None,memory=1<<30,readers={})
        try:
            p.check(n==len(raw),'generator')
            if path=='buffer':
                p.buffer_job(libs,pin,raw,level,t,out)
                if n>4*recipes.M:
                    # crossing probes are handled by the buffer adapter below
                    p.check(len(out['ranges'])==7,'4 MiB check')
            else:
                p.fd_job(tmp,pin,raw,path,out)
            out['stage']='valid'
        except Exception as e:
            out.update(stage='failed',error=str(e))
        print(json.dumps(out,sort_keys=True,separators=(',',':')),flush=True)
        del raw
if __name__=='__main__':
    # Isolated copy extends the three stock cuts by the first likely block edge.
    import inspect
    source=inspect.getsource(p.buffer_job)
    cuts='(4096,65536,1048576)'
    assert source.count(cuts)==1
    exec(source.replace(cuts,'(4096,65536,1048576,4194304)'),vars(p))
    run(Path(sys.argv[1]),*sys.argv[2:])
