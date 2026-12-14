#!/usr/bin/env python3
"""Untimed N4 comparisons. See protocol.md for scope and denominators."""
from pathlib import Path
import bz2, csv, gzip, hashlib, lzma, os, subprocess, sys, tempfile
here=Path(__file__).resolve().parent
p3=here.parent/'phase3'
review=Path(os.environ['REVIEW'])
pkg=Path(sys.argv[1]).resolve()
base='c89c88f26e4998b1166c3957dfc8df06e790a025'
generator='a17e897820d26f779a4a292ae178a443b9196d21:tests/independence/'
def must(ok):
    if not ok: raise RuntimeError('evidence mismatch')
def run(*args):
    return subprocess.check_output([sys.executable,here/'qualification/idle.py',*args],cwd=here)
def sha(raw):
    return hashlib.sha256(raw).hexdigest()
def rows(path):
    return list(csv.DictReader(path.open(),delimiter='\t'))
def get(spec):
    return run('git','show',spec)
def inputs(d):
    for key,subset in [('results','dev30'),('scale','scale9')]:
        for r in rows(p3/(key+'.tsv')):
            raw=run(d/'generate',r['input'],r['fnv'])
            must(len(raw)==int(r['n']))
            yield subset,r['input'],raw,int(r['c18']),int(r.get('adaptive_frame',r['adaptive']))
    for r in rows(p3/'validation/cross.tsv'):
        if r['variant']!='adaptive': continue
        data=get(base+':'+r['input'])
        must(sha(data)==r['sha256'])
        yield 'transfer12',r['input'],data,int(r['c18']),int(r['frame_bytes'])
    for r in rows(here/'model/iteration1.tsv'):
        if r['recipe']!='p3': continue
        name=r['case']
        if name.endswith(('1','8')):
            with (review/'mkt/data'/('enwik8' if name.startswith('text') else 'silesia.tar')).open('rb') as fp:
                if name.startswith('tar'): fp.seek(80<<20)
                data=fp.read(int(r['n']))
        elif name=='source.tar': data=run('git','-C',here.parents[2],'archive','--format=tar',base,'src')
        else: data=get(base+':tests/v12/r0.0.2/in/'+name)
        must(sha(data)==r['sha256'])
        yield 'model9',name,data,int(r['c18_rc']),int(r['frame'])
def external(data):
    sizes=[]
    for compress,restore in ((lambda x:gzip.compress(x,compresslevel=9,mtime=0),gzip.decompress),
                             (lambda x:bz2.compress(x,compresslevel=9),bz2.decompress),
                             (lambda x:lzma.compress(x,format=lzma.FORMAT_XZ,preset=6),lzma.decompress)):
        out=compress(data)
        must(restore(out)==data)
        sizes.append(len(out))
    return sizes
pins = {'native59-phase4-window1b':'9b0eec1ed2966d611e90b0752c06f7b00149b90934bbbeba00ffc9c8a36b9ac9',
        'native59-phase4-compare':'e546b80b71ca70d16a9479f64a4ac2c5f7965d756309c2d5f9d359837b7c891f',
        'native59-phase4-guarded':'68128e4c873ab08a30b48c9d6b01fcd7f8d0db971a91037742c06c602d6f6e57',
        'native59-phase4-control1b':'d3550b8dae7604893c997e435a0917e64a876cb4fcca959dc7b88eba68992157'}
must(sha((pkg/'SHA256SUMS').read_bytes())==pins[pkg.name])
for line in (pkg/'SHA256SUMS').read_text().splitlines():
    digest,path=line.split()
    must(sha((pkg/path).read_bytes())==digest)
duel=pkg.name=='native59-phase4-compare'
if duel:
    def panel(name):
        return {(r['subset'],r['input']):r for r in rows(here/'evidence'/name) if r['variant']=='adaptive'}
    guarded,sparse=panel('guarded.tsv'),panel('integrated.tsv')
writer=csv.writer(sys.stdout,delimiter='\t',lineterminator='\n')
writer.writerow('subset input bytes sha256 c18 p3_frame variant n4_frame price delta_p3 delta_c18 mode filtered frame_sha256 gzip9 bzip9 xz6'.split())
with tempfile.TemporaryDirectory() as tmp:
    d=Path(tmp)
    for f in ('inputs.c','indep.h'): (d/f).write_bytes(get(generator+f))
    run('cc','-O2','-I'+tmp,'generate.c',d/'inputs.c','-o',d/'generate')
    for i,(group,name,data,ref,old) in enumerate(inputs(d)):
        raw=d/'raw'
        raw.write_bytes(data)
        prefix=d/str(i)
        extra=external(data) if group=='model9' else ['NA']*3
        variants=['adaptive','striped'] if group=='model9' else ['adaptive']
        for v in (['compare'] if duel else variants):
            run(pkg/'cell.sh','native','prep',v+'_enc',prefix,'1',raw)
            run(pkg/'cell.sh','native-aa','check',v+'_dec',prefix,'4' if v=='striped' else '1',raw)
            frame=(d/(str(i)+'.'+v+'.n4')).read_bytes()
            must(frame[:2]==b'N4' and len(frame)<=len(data)+24 and ref>0)
            if duel:
                pair=[guarded[group,name],sparse[group,name]]
                expected=min(pair,key=lambda r:int(r['n4_frame']))
                must(sha(frame)==expected['frame_sha256'] and sha(data)==expected['sha256'])
            price=min(len(frame),len(data))
            writer.writerow([group,name,len(data),sha(data),ref,old,v,len(frame),price,
                             price-min(len(data),old),price-ref,frame[2],int.from_bytes(frame[8:12],'little'),
                             sha(frame),*extra])
            sys.stdout.flush()
    must(i==59)
