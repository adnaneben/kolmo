"""Recompute per-arm comparisons and enforce coverage without running a codec."""
from collections import defaultdict
import csv
from pathlib import Path
import sys

here=Path(__file__).resolve().parent
raw=Path(sys.argv[1]) if len(sys.argv)>1 else here
def read(p):
    with p.open() as f:
        yield from csv.DictReader(f)
def check(condition,msg):
    if not condition: raise ValueError(msg)
def declared(v):
    return (1048576,1143481,1246975,1359835,1482911,1617126,1763488,1923097)[v&7] << (v>>3) if v else 0

panels=defaultdict(list)
for name in ('inputs.csv','validation-inputs.csv'):
    for r in read(here/name): panels[r['panel']].append(r['input'])
arms=('plain','plain_on','stock','off','seq','display','palette','motion','all')
index=defaultdict(dict)
for name in ('base.csv','screen.csv','validation.csv'):
    for r in read(raw/name):
        key=r['input']
        check(r['T']=='1' and r['MiB']=='0' and r['exact']=='1',(key,name))
        check(r['arm'] not in index[key],(key,'duplicate'))
        index[key][r['arm']]=r

for panel,names in panels.items():
    for n in names:
        cells=index[n]
        check(sorted(cells)==sorted(arms),(n,'arm coverage'))
        check(cells['off']['cross_decode']=='exact',(n,'stock compatibility'))
        for target,control in (('plain_on','plain'),('off','stock')):
            check(cells[target]['frame_sha256']==cells[control]['frame_sha256'],(n,target))
        check(int(cells['stock']['frame'])<=int(cells['plain']['frame']),(n,'stock vs plain'))
        check(int(cells['all']['frame'])==min(int(c['frame']) for c in cells.values()),(n,'keep smaller'))
        for arm in arms[4:]:
            check(int(cells[arm]['frame'])<=int(cells['stock']['frame']),(n,arm))
            if cells[arm]['frame_sha256']!=cells['stock']['frame_sha256']:
                check(cells[arm]['cross_decode'] in ['exact','rejected'],(n,'missing stock check'))
out=csv.writer(sys.stdout,lineterminator='\n')
out.writerow(['panel','arm','reference','n','raw','bytes','reference_bytes','delta','percent','wins','ties','losses',
              'stock_rejects','peak_declaration_B','worst_delta','best_delta'])
for panel,names in panels.items():
    for arm,ref in [('stock','plain'),('seq','stock'),('display','seq'),('palette','display'),('motion','stock'),('all','stock')]:
        rows=[index[n][arm] for n in names]
        sizes=[int(r['frame']) for r in rows]
        b=[int(index[n][ref]['frame']) for n in names]
        delta=[x-y for x,y in zip(sizes,b)]
        out.writerow([panel,arm,ref,len(names),sum(int(r['raw']) for r in rows),sum(sizes),sum(b),sum(delta),
                      f"{100*sum(delta)/sum(b):.4f}",sum(x<0 for x in delta),delta.count(0),sum(x>0 for x in delta),
                      sum(r['cross_decode']=='rejected' for r in rows),max(declared(int(r['declaration'])) for r in rows),
                      max(delta),min(delta)])
