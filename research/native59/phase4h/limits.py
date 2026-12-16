"""Bounded additional integrated reader and J checks."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/limits.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import subprocess as sp
import json
import os
import sys
from direct import sha
from panel import generate
here=Path(__file__).resolve().parent


def run(d,a):
    p=a/'M'/'opt2'
    link=json.loads((p/'link.json').read_text())['clean']['command']
    # Keep the stock ancillary objects. Rebuild the amalgamation and changed codecs.
    objs=[s.replace('$scratch',str(a)) for s in link if s.endswith('.o') and not s.endswith('/j.o')]
    args=['cc','-O1','-g','-fno-omit-frame-pointer','-fsanitize=address,undefined','-fno-sanitize-recover=all']
    exe=d/'limits'
    sp.run([*args,'-Isrc','-DH4_COLUMNS',str(here/'limits.c'),'src/kolmo.c',*objs,
            *[str(here/i/name) for i,name in [('b','sort.c'),('j','j.c'),('e','e.c')]],
            '-lpthread','-lm','-o',exe],cwd=p,check=True)
    env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0')
    for key in ['text','x86','arm','offset','crossing']:
        seed,x=generate(key)
        got=sp.run([exe,str(len(x))],input=x,capture_output=True,env=env)
        if got.returncode:
            raise ValueError((key,got.returncode,got.stderr[-1500:]))
        vals=list(map(int,got.stderr.split()))
        f,y=got.stdout[:-len(x)],got.stdout[-len(x):]
        r=json.loads((d/(key+'.M.9.1.0.T.product')).read_text())
        assert y==x and sha(y)==r['source'] and sha(f)==r['wire'] and len(vals)==6
        print(json.dumps(dict(key=key,seed=seed,source=sha(x),restored=sha(y),frame=sha(f),n=len(x),
                    z=len(f),exe=sha(exe.read_bytes()),results=vals),sort_keys=True),flush=True)


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run(*map(Path,sys.argv[1:]))
