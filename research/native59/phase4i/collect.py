"""Assemble public ledgers from generated scratch once. Never ship input or binary files."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/collect.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from lab import *
from locked import verify_lock

def read(f):
    return map(json.loads,f.read_text().splitlines())
def store(f,rows):
    with f.open('w') as fp:
        for row in rows: fp.write(encode(row))
def normalize(o):
    if o['status']!='ok':return
    tags={'66':'B','67':'C','69':'E'}
    for c in o['calls']:c['codec']=tags.get(c['codec'],c['codec'])
    o['eligible']=sorted(set(tags.get(k,k) for k in o['eligible']))
def collect(d):
    verify_lock(d/'lib')
    dst=HERE/'evidence'
    dst.mkdir(exist_ok=True)
    raw=[]; direct=[]; extra=[]
    for split,kinds in [('dev',['IM','IR','IR0']),('transfer',[])]:
        for item in panel.catalog(split):
            path=d/'out'/split/item['id']
            direct.extend(read(path.with_suffix('.direct')))
            for suffix in ['stock','PM','PR','PR0',*kinds]:
                rows=list(read(path.with_suffix('.'+suffix)))
                assert len(rows)==(120 if suffix=='stock' else 30)
                for v in rows:
                    if len(v)>2:
                        extra.append(dict(id=v['plan']['id'],**{k:w for k,w in v.items() if k not in ('obs','plan')}))
                raw.extend(rows)
    for label in ('sizes-small','sizes-large','images'):
        raw.extend(read(d/(label+'.jsonl')))
    edge={r['id']:r for r in read(HERE/'d/edge-obs.jsonl')}
    for r in read(HERE/'d/edge-plan.jsonl'):
        raw.append(dict(plan=r,obs=edge[r['id']]))
    raw.sort(key=lambda v:v['plan']['id'])
    for row in raw:normalize(row['obs'])
    store(dst/'manifest.jsonl',(v['plan'] for v in raw))
    store(dst/'observations.jsonl',(v['obs'] for v in raw))
    store(dst/'primitive.jsonl',direct)
    store(dst/'contrasts.jsonl',extra)
    builds={p.stem:json.loads(p.read_text()) for p in sorted((d/'lib').glob('*.json'))}
    (dst/'builds.json').write_text(json.dumps(builds,sort_keys=True,indent=2)+'\n')
    print(len(raw),len(extra),len(direct))
if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    collect(Path(sys.argv[1]))
