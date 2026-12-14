"""Check reader admission and the old reader's result on every changed combined frame."""
import csv
import sys
from pathlib import Path
from screen import digest, run

root=Path(sys.argv[1])
steps=(1048576,1143481,1246975,1359835,1482911,1617126,1763488,1923097)
w=csv.writer(sys.stdout,lineterminator='\n')
w.writerow(['input','declared_bytes','candidate_at_minus_one','candidate_at_limit','stock_rc','stock_stdout_bytes'])
for csv_path in ('screen.csv','validation.csv'):
    for r in csv.DictReader((root/csv_path).open()):
        if r['arm']!='all' or not r['cross_decode']:
            continue
        name=r['input']
        raw=(Path('build/inputs')/name).read_bytes()
        path=Path('build/frames')/(name.replace('/','_')+'.0')/'all.1'
        frame=path.read_bytes()
        assert digest(frame)==r['frame_sha256']
        v=frame[11]
        declared=steps[v&7]<<(v>>3)
        exact=run('build/candidate',['-d','-T1','-M',str(declared),'-c',path])
        low=run('build/candidate',['-d','-T1','-M',str(declared-1),'-c',path])
        old=run('build/base',['-d','-T1','-c',path])
        assert exact.returncode==0 and exact.stdout==raw,(name,exact.stderr)
        assert low.returncode==1 and not low.stdout,(name,low.stderr)
        if r['cross_decode']=='rejected':
            assert old.returncode==1 and not old.stdout,(name,old.stderr)
        else:
            assert old.returncode==0 and old.stdout==raw
        w.writerow([name,declared,low.returncode,exact.returncode,old.returncode,len(old.stdout)])
