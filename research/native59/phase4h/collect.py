"""Save records from a fresh guarded scratch area. Never touch the locked inputs."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/collect.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import json
from pathlib import Path
import platform
import sys
from a.build import PINS
from direct import sha
from panel import fit,transfer
import identity
# D160-1 (2026-12-16): every control, product and primitive row must name the binaries that made
# it, and they must match the files present now. Committed evidence predates this check.


def collect(out,d,a):
    out.mkdir()
    def emit(name,rr):
        assert rr
        (out/(name+'.jsonl')).write_text(''.join(json.dumps(r,sort_keys=True,separators=(',',':'))+'\n' for r in rr))
    def read(s):
        return json.loads(s.read_text())
    controls=[read(r) for r in sorted(d.glob('*.*.*.*.*.json'))]
    products=[read(r) for r in sorted(d.glob('*.product'))]
    for r in controls+products:
        identity.bound(d,r)
    for stage in ('fit','transfer','coverage'):
        for kind,table in [('controls',controls),('product',products)]:
            emit(kind+'-'+stage,[r for r in table if r['stage']==stage])
    direct=[]
    for folder in [d,d/'withj',d/'j2']:
        for path in sorted(folder.glob('*.result')):
            r=read(path)
            identity.bound(folder,r)
            if folder==d/'withj':
                r['arm']='prefix'
            direct.append(r)
    emit('primitive',sorted(direct,key=lambda r:(r['key'],r['arm'])))
    builds={}
    for pin in PINS:
        for mode in ('opt','old','portable','opt2','old2','portable2'):
            p=a/pin/mode
            rows=read(p/'link.json')
            for exe,record in rows.items():
                assert record['sha256']==sha((p/exe).read_bytes())
            builds[pin+'/'+mode]=rows
    native={}
    for label,p in [('initial',d),('prefix',d/'withj'),('j2',d/'j2')]:
        for v in ['opt','portable']:
            q=p/v
            native[label+'/'+v]=dict(flags=(q/'flags').read_text().strip(),
                sha256={f.name:sha(f.read_bytes()) for f in sorted(q.iterdir()) if f.suffix in ('.a','.o') or f.name=='trial'})
    baseline={str(f.relative_to(a)):sha(f.read_bytes()) for pin in PINS for f in [a/pin/'clean',a/pin/'diagnostic']}
    old={k:sha((d/k).read_bytes()) for k in ('A','H')}
    (out/'builds.json').write_text(json.dumps(dict(incumbents=baseline,prior=old,native=native,
        overlays=builds,system=platform.system(),arch=platform.machine(),python=platform.python_version()),
        indent=2,sort_keys=True)+'\n')


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    collect(*map(Path,sys.argv[1:]))
