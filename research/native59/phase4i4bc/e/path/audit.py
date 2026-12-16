"""Audit the path receipts without reproducing any input or invoking any codec."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import hashlib,json,recipes
D=Path(__file__).resolve().parent
def load(name):
    return json.loads((D/name).read_text())
def rows(name):
    for line in (D/name).read_text().splitlines():
        yield json.loads(line)
def key(x):
    return tuple(x[k] for k in ('system','path','key','level','t','n'))
def audit():
    if not __debug__:raise RuntimeError('assertions required')
    b=load('build.json'); a=load('admit.json')
    h=D.parents[2]/'phase4i'/'checks'
    sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
    assert a['original']==sha(h/'range.c')
    assert sha(h/'path_check.py')=='b985aebbb71c23c6da4ce5c706818ce7f2321be541cacdef687c044d582ea685'
    baseline=json.loads((h/'paths-build.json').read_text())
    for pin in recipes.pins:
        assert a[pin]['library']==b[pin]['lib']==baseline[pin]['lib']
        assert b[pin]['pin']==load('../../matrix.json')['pins'][pin]
    plan=list(recipes.plan())
    ok=list(rows('paths.jsonl'))
    d={key(x):x for x in ok}
    assert len(ok)==len(d)==len(plan)==120 and set(d)==set(plan)
    misses=list(rows('attempts.jsonl'))
    assert len(misses)==18 and set(map(key,misses))=={k for k in plan if k[-1]>64*recipes.M}
    for x in misses:
        assert x['stage']=='failed' and x['size']==-99 and x['error']=='pack refused'
        assert d[key(x)]['source']==x['source'] and x['readers']=={}
    inputs={}; frames={}; nrange=0
    for x in ok:
        p,mode,kind,level,t,n=key(x)
        assert x['stage']=='valid' and x['memory']==1<<30 and x['workers'] is None
        assert x['size']>0 and len(bytes.fromhex(x['wire']))==32 and len(bytes.fromhex(x['source']))==32
        assert x['readers']=={q:x['source'] for q in recipes.pins}
        assert inputs.setdefault((kind,n),x['source'])==x['source']
        assert frames.setdefault((mode,kind,n),(x['wire'],x['size']))==(x['wire'],x['size'])
        if mode=='buffer':
            assert x['cap']==2*n+4096
            assert x['blocks']==len(x['route'].split(','))
            if n>64*recipes.M:assert x['blocks']==17
            window=[(0,1),(n,1),(n+1,1)]+[(k-1,3) for k in (4096,65536,recipes.M,4*recipes.M) if n>k]
            assert x['ranges']==[[pos,length,-16 if pos>n else min(n-pos,length)] for pos,length in window]
            nrange+=len(window)
        if mode=='pipe':
            assert x['short']==-7 and x['leaked_prefix']==3*recipes.M
            assert x['wrapper']==52 and x['wrapper']+sum(y['stored'] for y in x['segments'])==x['size']
            assert len(x['segments'])==4 and sum(y['n'] for y in x['segments'])==n
    assert len(inputs)==14 and len(frames)==16
    print('E paths',len(d),'rows',len(ok)*3,'cross-reads',nrange,'ranges',len(misses),'pre-encode adapter refusals')
    print([(k,z) for k,(_,z) in frames.items() if k[0]!='buffer' or k[-1]>64*recipes.M])
if __name__=='__main__':audit()
