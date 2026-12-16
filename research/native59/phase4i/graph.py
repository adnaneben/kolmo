"""Isolate the legal image leaf on three precommitted graph exposures.
The -9 controls in contrast.py all selected other coders. No primary vote.
"""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/graph.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from lab import *
from d.edge import generate
from locked import verify_lock
def run(d):
    verify_lock(d)
    base={r['id']:r for r in map(json.loads,(HERE/'d/edge-obs.jsonl').read_text().splitlines())}
    for recipe,l in [('pgm-small',9),('pgm-at',8),('pgm-large',8)]:
        item,x,_=generate(recipe)
        row=cell(item,x,'M',l,1)
        obs=base[row['id']]
        assert obs['blocks'][0]['codec']=='12'
        for arm in ['NM','IM']:
            r=cell(item,x,arm,l,1)
            o,f=system(d,r,x,policy=0,private=True,scalar=True)
            print(encode(dict(plan=r,obs=o,baseline=row['id'],delta=len(f)-obs['size'])),end='',flush=True)
if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run(Path(sys.argv[1]))
