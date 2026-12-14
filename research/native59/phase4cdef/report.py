"""Validate the full join, compute aggregate bytes, savings and heap bounds."""
import csv,sys
from pathlib import Path
from collections import defaultdict
here=Path(__file__).resolve().parent
def read(path):
    with (here/path).open() as f:
        return list(csv.DictReader(f,delimiter='\t' if path.endswith('tsv') else ','))
rows=read('evidence/panel.csv')
frames=read('evidence/frames.csv')
history=read('history/history.csv')
anchors=read('qualification/anchors/frames.tsv')
assert __debug__ and len(rows)==41 and len(history)==18 and len(anchors)==180
byname={(r['panel'],r['name']):r for r in rows}
assert len(byname)==len(rows)
groups=defaultdict(list)
for r in rows:
    groups[r['panel']].append(r)
    assert r['A']==r['C']==r['D'] and r['F']==r['G']
    assert int(r['oracle'])==min(int(r[f'arm{a}']) for a in range(-1,7))
    for k in 'EFGH':
        assert int(r['regret_'+k])==int(r[k])-int(r['oracle'])>=0
for anchor in anchors:
    row=byname[anchor['panel'],anchor['name']]
    assert anchor['decoded_sha256']==row['sha256']
    row[anchor['tool']]=anchor['bytes']
for old in history:
    row=byname[old['panel'],old['name']]
    assert old['raw_sha256']==row['sha256']
    for k in ['p3','p4']: row[k]=old[k+'_frame']
hashes={}
for f in frames:
    r=byname[f['panel'],f['name']]
    k=f['config']
    if len(k)==1:
        assert f['frame']==r[k] and f['verified']=='1'
        hashes[r['name'],k]=f['sha256']
    n=int(r['n'])
    a=int(f['planned'])
    inner=n+16+8*((n+1048575)//1048576)
    f['preferred_capacity']=20+inner
    f['bound_capacity']=20+n
    f['heap_at_bound']=int(f['encode_heap'])+(0 if a==-1 else n+16 if a==6 else inner)
for r in rows:
    assert len({hashes[r['name'],k] for k in 'ACD'})==1
    assert hashes[r['name'],'F']==hashes[r['name'],'G']
assert len(hashes)==328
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
