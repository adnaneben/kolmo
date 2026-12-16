#!/usr/bin/env python3
"""Untimed exposed-panel bridge check. Invoke via research/native59/devguard/devguard.py (was ../guard.py before 2026-12-16)."""
import csv
import hashlib
import os
from pathlib import Path
import subprocess
import sys
import tempfile

here = Path(__file__).resolve().parent
pkg, panel = (Path(x).resolve() for x in sys.argv[1:])
digest = lambda p: hashlib.sha256(p.read_bytes()).hexdigest()

def require(ok, what):
    if not ok:
        raise ValueError(what)

def records(p, sep='\t'):
    with p.open() as f:
        return list(csv.DictReader(f, delimiter=sep))

require(digest(panel/'cells.tsv') == '39879620b0dc5909ed1a01cdd3a9251993a6d72d5f37b3a80b686ae1d8b0c77c', 'panel')
require(digest(panel/'inputs.sha256') == '51b912427e8d34f89d6ef0fee3cd834d445e8f05fcd2408c980c5ffcf6482f7e', 'input manifest')
for arm in ('A', 'A2', 'H'):
    require(digest(pkg/('p4x-'+arm)) == digest(panel/'package'/('p4x-'+arm)), 'frozen '+arm)
for d, filename in [(panel,'inputs.sha256'), (panel/'package','SHA256SUMS'), (pkg,'binaries.sha256')]:
    subprocess.run(['shasum','-a','256','-c',filename],cwd=d,check=True,stdout=subprocess.DEVNULL)
anchors = {r['name']:r for r in records(here.parent/'qualification/anchors/frames.tsv') if r['tool']=='main'}
old = {r['name']:r for r in records(here.parent/'evidence/panel.csv',',')}
writer = csv.writer(sys.stdout,lineterminator='\n')
writer.writerow(['raw','case','raw_sha256','H','M','M_sha256','M_cli_reference','C','C_sha256','C_rc','checks'])
for row in records(panel/'cells.tsv'):
    raw = panel/row['raw']
    name = row['case']
    print('Untimed',row['raw'],file=sys.stderr)
    require(digest(raw)==row['raw_sha256']==old[name]['sha256'],name)
    with tempfile.TemporaryDirectory() as tmp:
        prefix = Path(tmp)/'fresh'
        def call(arm, mode, stage='x4_enc', t=1):
            op=[pkg/'cell.sh',arm,mode,stage,prefix,str(t),raw]
            result=subprocess.run(op,stdout=subprocess.PIPE)
            require(not result.stdout,'unexpected output')
            return result.returncode

        require(call('M','prep')==0,'main prepare')
        m = Path(str(prefix)+'.M.kolmo')
        c = Path(str(prefix)+'.C.block')
        if name in anchors:
            cli=anchors[name]['sha256']
            origin='pinned'
        else:
            env=dict(os.environ)
            env.pop('KOLMO_MEMLIMIT',None)
            output=subprocess.check_output([pkg/'main-cli','-9','-T1','-q','-c',raw],env=env)
            cli=hashlib.sha256(output).hexdigest()
            origin='fresh'
        require(cli==digest(m),'main/CLI disagreement on '+name)
        status=call('C','prep')
        require(status in (0,77),'codec 18 prepare')
        count=0
        for a in (['M','M2']+(['C','C2'] if status==0 else [])):
            for t in ([4,10] if a in ('M','C') else [1]):
                for op in ('x4_enc','x4_dec'):
                    require(call(a,'check',op,t)==0,(name,a,op,t))
                    count+=1
        if name.endswith('events.jsonl'):
            for a in ['A','H']:
                require(call(a,'prep')==0,'frozen prep')
                require(digest(Path(str(prefix)+'.'+a+'.p4x'))==row[a+'_sha256'],'frozen frame')
            for a in ['A','A2','H']:
                for op in ('x4_enc','x4_dec'):
                    require(call(a,'check',op,2)==0,'frozen readback')
                    count+=1
        require(c.exists()==(status==0),'unexpected block artifact')
        block_result=-3 if status==77 else c.stat().st_size
        require(not old[name]['c18_rc'] or block_result==int(old[name]['c18_rc']),'codec 18 price')
        writer.writerow([raw.name,name,digest(raw),row['H_bytes'],m.stat().st_size,digest(m),origin,
                         '' if status else block_result,'' if status else digest(c),block_result,count])
        sys.stdout.flush()
