"""Verify the frozen development table before aggregating the T1 rows."""
import csv
from pathlib import Path
from collections import defaultdict

folder=Path(__file__).resolve().parent
for table in ['predictors','stop','caps']:
    groups=defaultdict(list)
    with (folder/(table+'.csv')).open() as f:
        rows=list(csv.DictReader(f))
    for row in rows:
        groups[tuple(row[k] for k in ['file','block_MiB','cap','mask'])].append(row)
        assert row['plain_same']==row['restored']==row['threads_same']=='1'
        assert int(row['trial_e'])<=int(row['plain'])
        if row['codec']=='53': assert row['py_layout']=='1'
    for key,panel in groups.items():
        assert sorted(int(r['T']) for r in panel)==[1,4,10], key
        for field in ['frame_sha256','sha256','plain','stock_e','trial_e']:
            assert len(set(r[field] for r in panel))==1
    print(table,len(rows),'rows',len(groups),'T1/T4/T10 comparisons')
    r1=[r for r in rows if r['T']=='1']
    for mask in sorted(set(int(r['mask']) for r in r1)):
        relevant=[r for r in r1 if int(r['mask'])==mask]
        diffs=[int(r['delta_e']) for r in relevant]
        wins=sum(d<0 for d in diffs)
        losses=sum(d>0 for d in diffs)
        print('mask', mask, 'W/L/T',wins,losses,len(diffs)-wins-losses,
              'base',sum(int(r['stock_e']) for r in relevant),'delta',sum(diffs),
              'losses',[(r['file'],r['delta_e']) for r in relevant if int(r['delta_e'])>0])
