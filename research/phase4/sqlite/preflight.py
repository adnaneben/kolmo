#!/usr/bin/env python3
"""Untimed smoke tests for the frozen SQLite package. No scheduler activity."""
import csv, hashlib, subprocess, sys, tempfile
from pathlib import Path

if not __debug__: raise SystemExit('Run with assertions enabled')
root=Path(sys.argv[1]).resolve()
queue=Path(sys.argv[2])
def sha(p): return hashlib.sha256(p.read_bytes()).hexdigest()
assert sha(root/'SHA256SUMS')=='876711eb22d252b7bafb1bff250c5f06cf1ac6418572057f3752a6d83abe300d'
subprocess.run(['shasum','-a','256','-c','SHA256SUMS'],cwd=root,check=True,stdout=subprocess.DEVNULL)
def command(*args):
    if ' end ' not in queue.read_text().splitlines()[-1]: raise SystemExit('Quiet window in use')
    return subprocess.run([root/'cell.sh', *args],check=True,capture_output=True).stderr.decode().strip()
w=csv.writer(sys.stdout,lineterminator='\n')
w.writerow('arm fixture T level block_MiB cap bytes frame_sha256 exact'.split())
with tempfile.TemporaryDirectory(dir=root.parent) as d:
    tmp=Path(d)
    stock=None
    for arm,mask in [('stock',0),('stock-aa',0),('off',0),('affine',1),('float',2),('text',4),
                     ('float-text',6),('predictors',7),('stop',8),('all',15),('all',-1),('all',-2)]:
        t='4' if mask==4 else '10' if mask==6 else '1'
        level='-U' if mask==-1 else '-Ue'
        cap='512M' if mask==-2 else 'auto'
        block='0.0625' if mask==8 else 'auto'
        fixture='tall.db' if mask==8 else 'adv-repeat.db'
        src=root/'inputs'/fixture
        frame=tmp/(arm+str(mask)+'.k')
        restored=tmp/(arm+str(mask)+'.orig')
        diag=command(arm,t,level,'encode',src,frame,block,cap)
        command(arm,t,level,'decode',frame,restored,block,cap)
        assert src.read_bytes()==restored.read_bytes()
        if mask==0:
            if stock is None: stock=sha(frame)
            assert sha(frame)==stock
        elif mask==-1:
            baseline=tmp/'plain'
            command('stock',t,level,'encode',src,baseline,block,cap)
            assert sha(frame)==sha(baseline)
        else:
            table='caps' if mask==-2 else 'stop' if mask==8 else 'predictors'
            with (root/(table+'.csv')).open() as f:
                row,=[r for r in csv.DictReader(f) if r['T']==t and r['file']==fixture and r['block_MiB']==block
                      and r['cap']==cap and int(r['mask'])==(15 if mask==-2 else mask)]
            assert sha(frame)==row['frame_sha256']
            if mask==8: assert 'sql-cert 587 10 1 1469 1' in diag
        w.writerow([arm,fixture,t,level,block,cap,frame.stat().st_size,sha(frame),1])
