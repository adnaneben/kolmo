#!/usr/bin/env python3
"""Reduce Claude's unmodified window 1 rows. No new measurements."""
import csv, hashlib, statistics, sys
from pathlib import Path
from collections import defaultdict
root = Path(sys.argv[1]) / 'independence/phase3-window1-3e56814c'
path = root / 'rows.tsv'
print('source',hashlib.sha256(path.read_bytes()).hexdigest(),file=sys.stderr)
rows = list(csv.DictReader(path.open(), delimiter='\t'))
groups = defaultdict(list)
assert len(rows)==1584 and sum(r['restored']=='1' for r in rows)==1566
for r in rows:
    assert r['rc']=='0' and r['id_ok']==r['restored'] and r['restored'] in ('1','NA')
    if r['restored']=='NA':
        assert r['input']=='random' and r['cell']=='ref_bwt18_dec'
    if r['observed_sha256']:
        assert r['expect_sha256']==r['observed_sha256']
    groups[r['pair'],r['cell'],r['input'],int(r['block']),int(r['threads'])].append(r)
assert len(groups)==244
def values(group,arm,metric):
    vals=[float(r[metric]) for r in group if r['arm']==arm]
    assert len(vals)==3
    return statistics.median(vals)
def spread(g,arm):
    a=values(g,arm,'wall_s')
    return abs(values(g,arm+'-aa','wall_s')/a-1) if a else 0
out=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
out.writerow('stage input block threads wall_s ref_s wall_ratio cpu_s ref_cpu_s rss_bytes ref_rss_bytes size ref_size worst_AA_pct max_load flag'.split())
for (pair,cell,kind,n,t),g in sorted(groups.items()):
    if cell.startswith('ref_'): continue
    ref=g if pair in ['inv','fwd'] else groups[pair,'ref_bwt18_'+pair,kind,n,t]
    wall=values(g,'native','wall_s')
    rw=values(ref,'ref','wall_s')
    aa=max(spread(g,'native'),spread(ref,'ref'))
    load=max(float(r['load1_'+when]) for r in g+ref for when in ('before','after'))
    flag='decline' if kind=='random' else 'noise' if load>4 or aa>.05 else 'short' if min(wall,rw)<.005 else 'ok'
    out.writerow([cell,kind,n,t,wall,rw,round(wall/rw,4) if rw else 'NA',
        values(g,'native','cpu_s'),values(ref,'ref','cpu_s'),
        int(values(g,'native','peak_rss_bytes')),int(values(ref,'ref','peak_rss_bytes')),
        int(values(g,'native','out_bytes')),int(values(ref,'ref','out_bytes')),round(aa*100,3),load,flag])
