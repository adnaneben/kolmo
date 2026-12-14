"""Untimed per-frame validation. Run from the checkout root, in a serial process."""
import argparse
import csv
import hashlib
import os
from pathlib import Path
import subprocess
import sys

if not __debug__:
    raise RuntimeError('Run without Python optimisation. Byte comparisons require assertions.')

here = Path(__file__).resolve().parent
digest = lambda b: hashlib.sha256(b).hexdigest()
env = {k:v for k,v in os.environ.items() if not k.startswith('KOLMO_')}
arms = {'plain':('base','-U',''), 'stock':('base','-Ue',''),
        'plain_on':('candidate','-U','all'), 'off':('candidate','-Ue',''),
        **{name:('candidate','-Ue',name) for name in ['seq','display','palette','motion','all']}}

def run(exe, args, mode='', cli=True):
    for log in Path.home().glob("Kolmo-Reviews/review-*/evidence/quiet-window.log"):
        if ' start ' in log.read_text().splitlines()[-1]:
            raise SystemExit("Queue active. Stop before launching a new process.")
    return subprocess.run([exe,*(['-q','-f'] if cli else []),*args], env={**env,'KOLMO_P4_GIF':mode,'KOLMO_P4_TRACE':'1'},capture_output=True)

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('arm', nargs='+',choices=arms)
    p.add_argument('--corpus',type=Path,default=Path('build/inputs'))
    p.add_argument('--files',nargs='+')
    p.add_argument('--manifest',type=Path,default=here/'inputs.csv')
    p.add_argument('--threads',type=int,nargs='+',default=[1])
    p.add_argument('--caps',type=int,nargs='+',default=[0])
    p.add_argument('--out',type=Path,required=True)
    a=p.parse_args()
    save=Path('build/frames')
    save.mkdir(parents=True,exist_ok=True)
    with open(a.manifest) as src, a.out.open('w') as out:
        writer=csv.writer(out,lineterminator='\n')
        writer.writerow(['input','arm','T','MiB','raw','frame','codec','declaration','frame_sha256','exact','cross_decode','trials'])
        for row in csv.DictReader(src):
            name=row['input']
            if a.files and name not in a.files: continue
            original=a.corpus/name
            raw=original.read_bytes()
            assert digest(raw)==row['sha256'],name
            for cap in a.caps:
                sub=save/(name.replace('/','_')+'.'+str(cap))
                sub.mkdir(exist_ok=True)
                limits=['-M',str(cap)+'M'] if cap else []
                for arm in a.arm:
                    exe,level,mode=arms[arm]
                    for t in a.threads:
                        args=['-T'+str(t),*limits]
                        path=sub/(arm+'.'+str(t))
                        enc=run('build/'+exe,[level,*args,'-o',path,original],mode)
                        assert not enc.returncode,(name,arm,enc.stderr)
                        frame=path.read_bytes()
                        dest=sub/'restored'
                        dec=run('build/'+exe,['-d',*args,'-o',dest,path])
                        assert not dec.returncode and dest.read_bytes()==raw,(name,arm,dec.stderr)
                        if t!=1: assert frame==(sub/(arm+'.1')).read_bytes(),(name,arm,t)
                        if arm in ('plain_on','off'):
                            assert frame==(sub/('plain.1' if arm=='plain_on' else 'stock.1')).read_bytes(),(name,arm)
                        if arm not in ('plain','plain_on'):
                            assert len(frame)<=(sub/'plain.1').stat().st_size,(name,arm)
                        if mode and arm!='plain_on':
                            assert len(frame)<=(sub/'stock.1').stat().st_size,(name,arm)
                        cross=''
                        if arm=='off' or (mode and arm!='plain_on' and frame!=(sub/'stock.1').read_bytes() and t==1):
                            x=run('build/base',['-d',*args,'-o',dest,path])
                            if x.returncode:
                                assert arm!='off'
                                cross='rejected'
                            else:
                                assert dest.read_bytes()==raw
                                cross='exact'
                        writer.writerow([name,arm,t,cap,len(raw),len(frame),frame[44],frame[11],digest(frame),1,cross,enc.stderr.decode().strip().replace('\n',' ')])
                        out.flush()

if __name__=='__main__':
    main()
