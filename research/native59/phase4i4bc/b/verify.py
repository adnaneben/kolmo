"""Offline, no native loads or transfer activity. Validate charged B evidence."""
# SPDX-License-Identifier: Apache-2.0
import csv
import io
from collections import Counter
import json
from experiment import ARMS,H,HERE,control_identity,sha,receipt,line
from data import cases,tiny
from oracle import solve,candidates,emit

def read(path):
    return list(map(json.loads,path.read_text().splitlines()))

def project(rows):
    by={(r['id'],r['arm']):r for r in rows}
    assert len(by)==len(rows)==240
    charges={}
    for key,raw in cases():
        n=len(raw)
        for arm in ARMS:
            r=by[key,arm]
            assert (r['n'],r['cap'],r['raw'])==(n,2*n+4096,sha(raw))
            assert (0<r['rc']<=r['cap'] and r['restored']==sha(raw) and len(bytes.fromhex(r['wire']))==32
                    and r['charge']==min(n,r['rc'])) or (r['rc'] in (0,-3) and r['restored'] is None
                    and r['wire'] is None and r['charge']==n)
        assert len({by[key,arm]['wire'] for arm in ('18M','18R','18R0')})==1
        charges[key]=[by[key,arm]['charge'] for arm in ARMS]
    assert len(charges)==24
    out=io.StringIO()
    w=csv.writer(out,lineterminator='\n')
    w.writerow(['key',*ARMS])
    for key,row in charges.items():
        w.writerow([key,*row])
    w.writerow(['sum',*(sum(c) for c in zip(*charges.values()))])
    return out.getvalue()

def compare(rows):
    # Positive size B subsets use actual coded bytes. They may exceed raw.
    by={(r['id'],r['arm']):r for r in rows}
    for arm in ARMS:
        pairs=[(by[key,'TC1'],by[key,arm]) for key,_ in cases()]
        common=[(p['rc'],b['rc']) for p,b in pairs if min(p['rc'],b['rc'])>0]
        ds=[(p['charge']-b['charge'],p['id']) for p,b in pairs]
        yield dict(control=arm,charge=sum(b['charge'] for p,b in pairs),
                   win=sum(d<0 for d,k in ds),tie=sum(d==0 for d,k in ds),loss=sum(d>0 for d,k in ds),
                   best=min(ds),worst=max(ds),common=len(common),
                   tc_coded=sum(a for a,b in common),control_coded=sum(b for a,b in common))

def offline():
    b=json.loads((HERE/'build.json').read_text())
    assert b['controls']==control_identity()
    assert b['sources']=={p.name:sha(p.read_bytes()) for p in [HERE/'tc.c',HERE/'tc.h',H/'j/j.c']}
    rows=read(HERE/'rows.jsonl')
    assert project(rows)==(HERE/'charges.csv').read_text()
    assert ''.join(map(line,compare(rows)))==(HERE/'comparisons.jsonl').read_text()
    assert ''.join(map(line,solve()))==(HERE/'tiny.jsonl').read_text()
    assert [(r['id'],r['wire']) for r in read(HERE/'tiny.jsonl')]==[
        (r['id'],r['wire']) for r in read(HERE/'tiny-native.jsonl')]
    assert Counter(r['arm'] for r in rows)=={a:24 for a in ARMS}
    # Post hoc concentration check against the three largest KLZMA8 gains.
    paid={(r['arm'],r['id']):r['charge'] for r in rows}
    gains=sorted((paid['KLZMA8',k]-paid['TC1',k],k) for k,x in cases() if len(x)==16384)
    reject={k.partition('-')[0] for _,k in gains[-3:]}
    assert reject=={'chord','light','ramps'}
    assert [sum(paid[a,k] for k,x in cases() if k.partition('-')[0] not in reject)
            for a in ['TC1','KLZMA8','B']]==[43237,39892,42278]
    assert all(paid['TC1',k]<min(paid[a,k] for a in ['18M','18R','18R0','B','KLZMA8'])
               for k,x in cases() if k.startswith('chord-'))
    assert paid['TC1','math-16384']-paid['18M','math-16384']==955
    assert paid['TC1','conflict-16384']-paid['J','conflict-16384']==2774
    print('B verified 240 arm receipts, paired contrasts, 16 exact tiny optima and 3 sources')

def full(d):
    rows=read(d/'tc.jsonl')+read(d/'control.jsonl')
    by={(r['id'],r['arm']):r for r in rows}
    vectors=read(d/'vectors.jsonl')
    assert len(vectors)==64
    native=[]
    for (key,x),r in zip(tiny(),vectors[:16],strict=True):
        assert (r['id'],r['raw'],r['n'],r['mode'])==(key,sha(x),len(x),1)
        native.append(receipt(key,x,'TC1',bytes.fromhex(r['wire']),len(r['wire'])//2))
    results=list(solve())
    for u,v in zip(native,results,strict=True):
        assert u['wire']==v['wire'] and u['rc']==v['greedy']>=v['minimum']
    for key,x in cases():
        offers=list(candidates(x))
        for mode in (0,1):
            wire,counts=emit(x,offers,mode)
            r=by[key,'TC'+str(mode)]
            assert r==receipt(key,x,r['arm'],wire,len(wire))
            r.update(counts)
    return {'rows.jsonl':''.join(map(line,rows)), 'tiny.jsonl':''.join(map(line,results)),
            'tiny-native.jsonl':''.join(map(line,native)), 'charges.csv':project(rows),
            'comparisons.jsonl':''.join(map(line,compare(rows))),
            'build.json':(d/'build.json').read_text()}

if __name__=='__main__':
    import sys
    from pathlib import Path
    if not __debug__: raise RuntimeError('assertions required')
    if len(sys.argv)==3 and sys.argv[1]=='record':
        for name,s in full(Path(sys.argv[2])).items():
            with (HERE/name).open('x') as f:
                f.write(s)
    else:
        assert len(sys.argv)==1
        offline()
