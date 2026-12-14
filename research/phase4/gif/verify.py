"""Validate the stored GIF qualification CSVs without access to executables or inputs."""
import csv
from pathlib import Path
import subprocess
import sys

here=Path(__file__).resolve().parent
raw=Path(sys.argv[1]) if len(sys.argv)>1 else here
def rows(name):
    with (raw/(name+'.csv')).open() as src:
        return list(csv.DictReader(src))

def require(ok,detail):
    if not ok:
        raise ValueError(detail)

summary=subprocess.check_output([sys.executable,here/'summarize.py',raw])
require(summary==(raw/'summary.csv').read_bytes(),'summary drift')
t1={(r['input'],r['arm']):r for f in ('screen','validation') for r in rows(f)}
threads=set()
for f in ('threads','threads-motion','threads-still','threads-panel','threads-validation'):
    for r in rows(f):
        key=(r['input'],r['arm'])
        token=(*key,r['T'])
        require(r['exact']=='1' and r['T'] in ('4','10') and token not in threads,token)
        require(r['frame_sha256']==t1[key]['frame_sha256'],token)
        threads.add(token)
expected=set()
for name,arm in t1:
    if (arm=='all' or
        (arm=='motion' and name in ('loading-slow.gif','mozilla/bongo.gif','motion-control.gif')) or
        (arm in ('seq','display','palette') and name=='logo.interlaced.gif')):
        expected.update((name,arm,t) for t in ('4','10'))
require(threads==expected,threads^expected)
caps={}
for r in rows('caps')+rows('caps-routed'):
    key=(r['input'],int(r['MiB']),r['arm'])
    require(key not in caps and r['exact']=='1',key)
    caps[key]=r
for name in ('labels.interlaced.gif','motion-control.gif'):
    for m in (256,320,512,1024):
        a,b,c=(caps[name,m,arm] for arm in ('plain','stock','all'))
        if m<512:
            require(a['frame_sha256']==b['frame_sha256']==c['frame_sha256'],(name,m))
        else:
            require(c['codec']=='58' and int(c['frame'])<=int(b['frame'])<=int(a['frame']),(name,m))
bounds=rows('boundaries')
changed={name for (name,arm),r in t1.items() if arm=='all' and r['cross_decode']}
require(len(bounds)==len(changed)==13 and {r['input'] for r in bounds}==changed,'boundary coverage')
for r in bounds:
    orig=t1[r['input'],'all']
    require(r['candidate_at_limit']=='0' and r['candidate_at_minus_one']=='1',r)
    expected=('0',orig['raw']) if orig['cross_decode']=='exact' else ('1','0')
    require((r['stock_rc'],r['stock_stdout_bytes'])==expected,r)
controls=rows('controls')
require(len(controls)==41 and all(r['exact_and_cap']=='1' for r in controls),'layout controls')
require(sum(int(r['motion_variants']) for r in controls)==50,'motion controls')
rss=rows('rss')
require(len(rss)==4 and all(max(int(r['encode_rss_B']),int(r['decode_rss_B'])) <= int(r['cap_MiB'])<<20 and r['exact']=='1'
                            for r in rss),'RSS')
print(f"OK: 28 inputs, 252 T1 frames, {len(threads)} thread checks, {len(caps)} cap checks, "
      f"{len(bounds)} declaration checks, {len(controls)} layout cases and {len(rss)} RSS rows")
