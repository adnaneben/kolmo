"""Validate the full join, compute aggregate bytes, savings and heap bounds."""
import csv,sys
from pathlib import Path
from collections import defaultdict
# Changed 2026-12-16 (finding B155-3): the -O protection was itself an assert, so
# python -O stripped it with every other check. Checks are now explicit. The
# committed totals.csv and capacity.csv were written by the earlier version.
if not __debug__:
    raise SystemExit('report.py: refusing python -O')
def require(ok,what):
    if not ok:
        raise SystemExit('report.py: check failed: '+what)
here=Path(__file__).resolve().parent
def read(path):
    with (here/path).open() as f:
        return list(csv.DictReader(f,delimiter='\t' if path.endswith('tsv') else ','))
rows=read('evidence/panel.csv')
frames=read('evidence/frames.csv')
history=read('history/history.csv')
anchors=read('qualification/anchors/frames.tsv')
require(len(rows)==41 and len(history)==18 and len(anchors)==180,'row counts')
byname={(r['panel'],r['name']):r for r in rows}
require(len(byname)==len(rows),'unique panel names')
groups=defaultdict(list)
for r in rows:
    groups[r['panel']].append(r)
    require(r['A']==r['C']==r['D'] and r['F']==r['G'],'A=C=D and F=G sizes: '+r['name'])
    require(int(r['oracle'])==min(int(r[f'arm{a}']) for a in range(-1,7)),'oracle: '+r['name'])
    for k in 'EFGH':
        require(int(r['regret_'+k])==int(r[k])-int(r['oracle'])>=0,'regret '+k+': '+r['name'])
for anchor in anchors:
    row=byname[anchor['panel'],anchor['name']]
    require(anchor['decoded_sha256']==row['sha256'],'anchor digest: '+anchor['name'])
    row[anchor['tool']]=anchor['bytes']
for old in history:
    row=byname[old['panel'],old['name']]
    require(old['raw_sha256']==row['sha256'],'history digest: '+old['name'])
    for k in ['p3','p4']: row[k]=old[k+'_frame']
hashes={}
for f in frames:
    r=byname[f['panel'],f['name']]
    k=f['config']
    if len(k)==1:
        require(f['frame']==r[k] and f['verified']=='1','frame size or verification: '+f['name']+' '+k)
        hashes[r['name'],k]=f['sha256']
    n=int(r['n'])
    a=int(f['planned'])
    inner=n+16+8*((n+1048575)//1048576)
    f['preferred_capacity']=20+inner
    f['bound_capacity']=20+n
    f['heap_at_bound']=int(f['encode_heap'])+(0 if a==-1 else n+16 if a==6 else inner)
for r in rows:
    require(len({hashes[r['name'],k] for k in 'ACD'})==1,'A, C and D frames identical: '+r['name'])
    require(hashes[r['name'],'F']==hashes[r['name'],'G'],'F and G frames identical: '+r['name'])
require(len(hashes)==328,'328 single-letter frames')
def write(path,records):
    with (here/'evidence'/path).open('w') as o:
        w=csv.DictWriter(o,fieldnames=list(records[0]),lineterminator='\n')
        w.writeheader()
        w.writerows(records)
results=[]
for g,part in groups.items():
    v=dict(panel=g,inputs=len(part))
    for k in 'n c18 p3 p4 main release A B C D E F G H oracle'.split():
        v[k]=sum(int(r[k]) for r in part) if part[0].get(k) else ''
    for k in ['G','H']:
        v[k+'_regret']=v[k]-v['oracle']
        v[k+'_misses']=sum(r[k]!=r['oracle'] for r in part)
    results.append(v)
write('totals.csv',results)
write('capacity.csv',[{k:f[k] for k in ['panel','name','config','preferred_capacity','encode_heap','bound_capacity','heap_at_bound','decode_heap']} for f in frames])
