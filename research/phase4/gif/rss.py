"""Diagnostic process RSS on routed inputs with 512 MiB caps. No timing."""
import csv
import os
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from screen import env
w=csv.writer(sys.stdout,lineterminator='\n')
w.writerow(['input','mode','cap_MiB','frame','encode_rss_B','decode_rss_B','exact'])
def cmd(exe,args,mode):
    for log in Path.home().glob('Kolmo-Reviews/review-*/evidence/quiet-window.log'):
        if ' start ' in log.read_text().splitlines()[-1]:
            raise SystemExit('Queue active')
    with subprocess.Popen(['build/'+exe,'-T1','-q','-M','512M',*args],env={**env,'KOLMO_P4_GIF':mode}) as proc:
        _,status,ru=os.wait4(proc.pid,0)
        proc.returncode=os.waitstatus_to_exitcode(status)
        assert proc.returncode==0
        return ru.ru_maxrss*(1 if sys.platform=='darwin' else 1024)
for name in ['labels.interlaced.gif','motion-control.gif']:
    path=Path('build/inputs')/name
    for exe,mode,arm in [('base','','stock'),('candidate','all','all')]:
        with TemporaryDirectory(dir='build') as d:
            frame=Path(d)/'image.k'
            restore=Path(d)/'out'
            enc=cmd(exe,['-Ue','-o',frame,path],mode)
            dec=cmd(exe,['-d','-o',restore,frame],'')
            assert restore.read_bytes()==path.read_bytes()
            assert frame.read_bytes()==(Path('build/frames')/(name+'.512')/(arm+'.1')).read_bytes()
            w.writerow([name,arm,512,frame.stat().st_size,enc,dec,1])
            assert max(enc,dec)<=512<<20
