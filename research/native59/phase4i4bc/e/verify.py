"""Check the request ledger and stock controls offline. No native jobs."""
# SPDX-License-Identifier: Apache-2.0
import csv,json,hashlib
from pathlib import Path
HERE=Path(__file__).resolve().parent
E=HERE/'evidence'
def digest(p):
    return hashlib.sha256(p.read_bytes()).hexdigest()
def rows(name):
    with (E/(name+'.csv')).open() as f:
        for r in csv.DictReader(f):
            yield {k:(v if k in ['case','wire','site'] else int(v)) for k,v in r.items()}
def verify():
    if not __debug__:raise RuntimeError('assertions required')
    pins=json.loads((HERE.parent/'matrix.json').read_text())['pins']
    b=json.loads((E/'builds.json').read_text())
    assert set(b['errors'])=={'M-slab-O'} and 'chosen' in b['errors']['M-slab-O']
    assert b['resumed']['driver']==digest(HERE/'run.c')
    ks={p+'-'+mode+'-O' for p in ('M','R','R0') for mode in ('slab','stock')}
    assert set(b['build'])==ks|{'M-slab-T','M-slab-A'}
    for case,meta in b['build'].items():
        pin=case.split('-')[0]
        assert meta['pin']==pins[pin]
        assert meta['upstream']==b['build'][pin+'-stock-O']['upstream']
        assert meta['files']['vectors.h']==digest(HERE/'vectors.h')
        assert meta['files']['meter.h']==digest(HERE/'meter.h')
        for f,h in meta['upstream'].items():
            if 'slab' in case and f=='klz.c':assert h!=meta['files'][f]
            else: assert h==meta['files'][f]
    serial=list(rows('serial'))
    s={(r['case'],r['id']):r for r in serial}
    assert len(s)==len(serial)==72
    lengths=[4095,4096,4097,4097,4096,4095,65535,65536,65537,65535,65536,65537]
    for arm in sorted(ks):
        pin=arm.split('-')[0]
        batch=[s[arm,i] for i in range(12)]
        assert [x['n'] for x in batch]==lengths
        assert [x['sub'] for x in batch]==[1,1,1,2,2,2]*2
        for i,x in enumerate(batch):
            ref=s[pin+'-stock-O',i]
            assert x['z']==ref['z'] and x['wire']==ref['wire']
            assert x['selected']==int('slab' in arm and x['n']<=65536)
            assert not x['dec_selected']
            if i==9:assert not x['z'] and x['wire']=='-' and not x['dec_calls']
            else: assert 0<x['z']<x['n'] and len(bytes.fromhex(x['wire']))==32 and x['dec_calls']==2
            assert x['enc_idle']==x['dec_idle']
            assert x['enc_idle']==(0 if arm!='M-stock-O' else (393280 if i<3 else 786496))
            assert x['enc_high']<=ref['enc_high'] and x['dec_high']<=ref['dec_high']
            assert x['enc_high']<=4*1024*1024
        print(arm, 'max', max(x['enc_high'] for x in batch), 'all requested',sum(x['enc_bytes'] for x in batch),
            'steps higher', [x['id'] for x in batch if x['enc_bytes']>s[pin+'-stock-O',x['id']]['enc_bytes']])
    cohort=list(rows('group'))
    g={(x['case'],x['team'],x['readers']):x for x in cohort}
    assert len(g)==len(cohort)==44
    for build in ('M-stock-O','M-slab-O','M-slab-A','M-slab-T'):
        for t in (1,2,4,10):
            for d in sorted({0,t,t//2}):
                x=g[build,t,d]
                assert x['cap']==x['refused']+1 and x['after_join']==0
                assert 0<x['barrier_live']<=x['sum_high']<=x['cap']
                arm='M-stock-O' if 'stock' in build else 'M-slab-O'
                w=g[arm,1,0];r=g[arm,1,1]
                for key in ('barrier_live','sum_high','calls','requested','cap'):
                    assert x[key]==(t-d)*w[key]+d*r[key]-(65536*(t-1) if key=='cap' else 0)
                assert x['barrier_live']==(802900 if 'stock' in build else 409620)*(t-d)+887*d
    denied=list(rows('deny'))
    assert len(denied)==11
    assert [(x['reader'],x['ordinal']) for x in denied]==[(r,o) for r in (0,1) for o in range(1,3 if r else 10)]
    for row in denied:
        assert row['case']=='M-slab-O' and row['retry']==1 and not row['success']
        assert row['count']==(2 if row['reader'] else 9)
        assert row['high']<=409620
    import subprocess,sys
    subprocess.run([sys.executable,'-B',str(HERE/'path'/'audit.py')],check=True)
if __name__=='__main__':verify()
