"""Measure operation counts, lengths and byte agreement only."""
import csv
from hashlib import sha256
from pathlib import Path
import subprocess
import sys
import zlib
from cases import cases

if not __debug__:
    raise SystemExit('run with assertions enabled')
fields=('ways,bytes,pdx,streams,matched,rebuilt,reflate,type1,ref_calls,calls,hits,ref_trials,trials,'
        'keep_checks,ref_work,work,limit,layout,waste,fills,evictions,comparisons,mismatches,'
        'comparison_bound,cache_bytes,entry_bytes,verified').split(',')
w=Path('build/pdf-repeat')
raw=w/'input.pdf'
pdx=w/'result.pdx'
writer=csv.writer(sys.stdout,lineterminator='\n')
writer.writerow(['case','zlib','input_sha256','pdx_sha256','gate','kinds','max_layout','max_inflate','reject',*fields])
for name,data,opts in cases():
    raw.write_bytes(data)
    args=[opts.get(k,1024 if k=='gate' else 0) for k in ('gate','kinds','layout','inflate','reject')]
    result=subprocess.check_output([sys.argv[1],raw,pdx,*map(str,args)],text=True)
    counts=list(map(int,result.strip().split(',')))
    assert len(counts)==len(fields)
    v=dict(zip(fields,counts))
    writer.writerow([name,zlib.ZLIB_RUNTIME_VERSION,sha256(data).hexdigest(),sha256(pdx.read_bytes()).hexdigest(),*args,*counts])
    sys.stdout.flush()
    assert v['ref_work']==v['work'] and v['ref_calls']==v['calls']+v['hits']
    if name=='repeat': assert v['hits']==23 and v['calls']==1
    if name=='unique': assert v['hits']==0
    if name=='collision': assert v['mismatches']==2 and v['hits']==(2 if v['ways']==1 else 3)
    if name=='collision-churn': assert v['mismatches']==31 and v['hits']==(0 if v['ways']==1 else 30)
    if name=='three-way-churn': assert v['hits']==0
    if name=='multi-trial': assert v['hits']==7 and v['ref_trials']>8
    if name in ('gate-inclusive','inflate-exact','default-only'): assert v['hits']==3
    if name in ('gate-exclusive','inflate-short','stored-only','no-match'): assert v['matched']==0
    if name=='layout-2': assert v['rebuilt']==2 and v['hits']==1
    if name=='layout-2-minus': assert v['rebuilt']==1 and v['hits']==0
    if name=='type1-context': assert v['type1']==3 and v['hits']==5
    if name=='keep-reject': assert v['rebuilt']==0 and v['keep_checks']==8
    if name=='bad-trailer': assert v['hits']==1 and v['streams']==2 and v['waste']>0
    if name=='work-stop': assert 1<v['streams']<100 and v['work']>v['limit'] and v['hits']==v['streams']-1
