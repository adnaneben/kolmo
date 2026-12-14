#!/usr/bin/env python3
"""Package only the local executables used to produce the committed evidence."""
import csv, hashlib, shutil, subprocess, sys
from pathlib import Path

base='8e2d15029a09eebb9060f473a774c944774304c8'
trial='cabfc7e6d6ce1ad8e4e83c16b87e5d0ab2fd4834'
evidence='27839bf5374fc7d46ac36659caf43c97956b91a2'
d=Path('research/phase4/sqlite')
out=Path(sys.argv[1])
dev=Path(sys.argv[2])
def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()
def verify(path, expected):
    if digest(path)!=expected: raise SystemExit('hash mismatch for '+str(path))
stock=Path('build/main')
candidate=Path('build/trial2')
verify(stock,'8430bac19c436566a77be2e599f4350f42075dbcd74d1fcb0e98ba5b88699ec1')
verify(candidate,'cc0045cf7de2ae6519181cd18a60b941195559dc0819cc63d57fcfd9c676402c')
verify(d/'experiment.patch','1a3b62ae1e336dc6cbc7e5b0c676d5b9597e19d307f2c47e0a25d52079eb5544')
inputs={}
for table in ('stop','caps','predictors','edges'):
    p=d/(table+'.csv')
    if subprocess.check_output(['git','show',evidence+':'+str(p)])!=p.read_bytes():
        raise SystemExit('unverified input ledger '+str(p))
    with p.open() as f:
        for row in csv.DictReader(f):
            name=row['file'] if table!='edges' else 'edge-'+row['fixture']+'.db'
            item=(row['sha256'],int(row['raw']))
            if inputs.setdefault(name,item)!=item: raise SystemExit('inconsistent row '+name)
if len(inputs)!=16: raise SystemExit('incomplete panel')
paths={}
for name,(sha,n) in inputs.items():
    if name in ('docs.db','tall.db'): src,group=Path('build/p4inputs'), 'generated'
    elif name.startswith('edge-'): src,group=Path('build'),'boundary'
    elif name.startswith('sq-'): src,group=Path('tests/v12/codecs/sqlite/in'),'pinned'
    elif name.startswith('adv-'): src,group=Path('tests/sqlite'),'control'
    elif name=='README.md': src,group=Path('.'),'control'
    else: src,group=dev,'development'
    verify(src/name,sha)
    if (src/name).stat().st_size!=n: raise SystemExit('size mismatch '+name)
    paths[name]=(src/name,group)
out.mkdir()
(out/'inputs').mkdir()
with (out/'inputs.csv').open('w') as f:
    w=csv.writer(f,lineterminator='\n')
    w.writerow(['file','group','bytes','sha256'])
    for name in sorted(paths):
        src,group=paths[name]
        sha,n=inputs[name]
        dst=out/'inputs'/name
        shutil.copyfile(src,dst)
        verify(dst,sha)
        w.writerow([str(dst.relative_to(out)),group,n,sha])
for arm in ('stock','stock-aa','candidate'):
    b=candidate if arm=='candidate' else stock
    shutil.copy2(b,out/arm)
    verify(out/arm,digest(b))
    stamp=base+'\n'
    if arm=='candidate':
        stamp=(f'base {base}\nresearch {trial}\nevidence {evidence}\n'
               f'patch SHA256 {digest(d/"experiment.patch")}\nCFLAGS -O3 -mcpu=native -DP4_SQL_ABLATE -ffp-contract=off\n')
    (out/(arm+'.commit')).write_text(stamp)
for name in ('cell.sh','experiment.patch','stop.csv','caps.csv','predictors.csv','edges.csv'):
    shutil.copy2(d/name,out/name)
files=sorted(p for p in out.rglob('*') if p.is_file())
(out/'SHA256SUMS').write_text(''.join(f'{digest(p)}  {p.relative_to(out)}\n' for p in files))
print('SHA256SUMS',digest(out/'SHA256SUMS'))
