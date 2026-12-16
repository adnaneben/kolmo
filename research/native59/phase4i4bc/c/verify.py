"""Offline only. Check source locks, frame ledgers, order and stacking without running codecs."""
# SPDX-License-Identifier: Apache-2.0
from collections import Counter
import copy,csv,hashlib,io,json,random,re,sys
from pathlib import Path
from recipes import KEYS, ARMS, AUTO, generate
C=Path(__file__).resolve().parent
I=C.parents[1]/'phase4i'
sha=lambda b:hashlib.sha256(b).hexdigest()
read=lambda f:json.loads(f.read_text())
pins={'M-clean','R-clean','R0-clean'}

def projected(name,rows,write):
    b=io.StringIO()
    w=csv.DictWriter(b,fieldnames=list(rows[0]),lineterminator='\n')
    w.writeheader()
    w.writerows(rows)
    file=C/name
    if write:file.write_text(b.getvalue())
    assert file.read_bytes()==b.getvalue().encode(),name

def win(x):
    # Independent reference for untransformed inputs, including the two STORE escapes.
    slots={}
    hits=0
    for i in range(1017):
        z=int.from_bytes(x[i:i+8],'little')
        h=((z & 0xffffffff)*2654435761 ^ (z>>32)*2246822519)>>23 & 511
        hits+=slots.get(h)==z
        slots[h]=z
    return hits

def check_read(r,n,src,cap,private,own=False):
    assert 52<=r['size']<=cap and r['restored']==src
    assert re.fullmatch('[a-f0-9]{64}',r['wire'])
    assert set(r['readers'])==pins.union({'IM-clean','IM-scalar'} if private else set(),
                                       {'own'} if own else set())
    for role,rc in r['readers'].items():
        if private and role in pins:assert rc<0
        else:assert rc==n

def check_case(case):
    key=case['key']
    x=generate(key)
    n,src,cap=len(x),sha(x),2*len(x)+4096
    assert (n,src,cap)==(case['n'],case['source'],case['cap'])
    assert [(a['arm'],a['level'],a['t']) for a in case['auto']]==AUTO
    frames={}
    row={'key':key,'n':n}
    traces=0
    for a in case['auto']:
        arm,l,t=a['arm'],a['level'],a['t']
        check_read(a,n,src,cap,arm in ('P','Q'),arm in ('G','Q'))
        assert sum(a['costs'].values())==a['size'] and a['block']['raw']==n
        assert 0<a['declared']<=1<<30
        if l==8 and arm in ('M','P','G','Q') and (arm!='P' or t==1):
            assert a['trace_equal'] and a['workers']==1
            traces+=1
            assert a['calls'] and bool(a['probe'])==(arm in ('G','Q'))
        if l==8 and t==1 and arm in ('P','Q'):
            assert a['scalar_equal']
            traces+=1
        if t==1:
            frames[arm,l]=a
            row[arm+str(l)]=a['size']
        else:
            b=frames[arm,l]
            for f in ('wire','size','block','declared'):
                assert a[f]==b[f]
            if 'probe' in a:assert a['probe']==b['probe']
    assert traces==12
    base=frames['M',8]
    f=base['block']['flag']
    assert f in (0,1,2,4)
    probe,=frames['G',8]['probe']
    assert [probe]==frames['Q',8]['probe']
    assert probe['flag']==f and probe['n']==case.get('tn',n)
    hits=probe['hits']
    assert len(hits)==2 and min(hits)>=0 and max(hits)<=1017
    if not f:assert hits==[win(x[:1024]),win(x[-1024:])]
    if 'hits' in case:assert case['hits']==hits
    gate=min(hits)>=255
    for later,old in [('G','M'),('Q','P')]:
        a=frames[later,8]
        if gate:
            assert a['block']['codec']=='24' and a['block']['flag']==f
            assert any(z['codec']=='24' and z['level']==1 and z['raw']==probe['n']
                       for z in a['calls'])
        else:assert a['wire']==frames[old,8]['wire']
    row.update(flag=f,head=hits[0],tail=hits[1],gate=int(gate),
               G_M=row['G8']-row['M8'],Q_P=row['Q8']-row['P8'],P_M=row['P8']-row['M8'],
               Q_G=row['Q8']-row['G8'],interaction=row['Q8']-row['P8']-row['G8']+row['M8'])
    for arm,reference in [('M','M'),('P','P'),('G','M'),('Q','P')]:
        row[arm+'_8_over_7']=max(0,row[arm+'8']-row[reference+'7'])
        row[arm+'_9_over_8']=max(0,row[reference+'9']-row[arm+'8'])
    z=case['forced']
    if base['block']['codec']!='18':
        assert not z and case['reason']=='no comparable selected block'
        assert base['block']['codec']=='0' and row['M8']==52+n
        return row,[],[]
    assert case['meta']==base['costs']['transform_meta']
    assert re.fullmatch('[a-f0-9]{64}',case['transformed'])
    if not f:assert case['transformed']==src
    if f==4:assert case['tn']<=n+n//8+16384
    assert [(r['mode'],r['arm']) for r in z]==[(m,k) for m in
            (['plain','transform'] if f else ['plain']) for k in ARMS]
    sz={}
    cells=[]
    for r in z:
        m,k=r['mode'],r['arm']
        status=r['status']
        meta=case['meta'] if m=='transform' else 0
        if status in ('coded','stored'):
            check_read(r,n,src,cap,k=='B')
            assert r['size']==(52+n if status=='stored' else 52+meta+r['rc']+(k=='B'))
            if status=='coded':assert 0<r['rc'] and r['size']<52+n
            else:assert r['rc']<=0 or r['rc']+meta+(k=='B')>=n or (
                    k=='B' and r['rc']+1>=(case['tn'] if m=='transform' else n))
            sz[m,k]=r['size']
        else:
            assert k=='26' and 'size' not in r
            assert status==('not applicable' if m=='plain' else 'requires plain input')
        cells.append(dict(key=key,mode=m,flag=f if m=='transform' else 0,arm=k,status=status,
                          size=r.get('size'),delta_against_M8=r['size']-row['M8'] if r.get('size') else None))
    mode='transform' if f else 'plain'
    assert row['M8']==sz[mode,'18']
    assert row['P8']==sz[mode,'B']
    if gate:assert row['G8']==row['Q8']==sz[mode,'L1']
    best=min(sz.values())
    row.update(best_tested=best,M8_regret=row['M8']-best,G8_regret=row['G8']-best)
    effects=[]
    if f:
        for k in ARMS:
            if k in ('18','26'):continue
            b,w=sz['plain','18'],sz['transform','18']
            a,t=sz['plain',k],sz['transform',k]
            u,v=1-a/b,1-t/w
            label=('conflicts' if t>w else 'amplifies' if v-u>=.005 else
                   'absorbed' if v<u/2 else 'stacks')
            effects.append(dict(key=key,flag=f,arm=k,base=b,alt=a,base_tf=w,alt_tf=t,
                           delta_plain=a-b,delta_tf=t-w,alone_pct=round(100*u,4),
                           with_pct=round(100*v,4),interaction=label))
    return row,cells,effects

def audit(write=False):
    build=read(C/'builds.json')
    lock=read(I/'LOCK.json')
    assert build['pins']==lock['pins']
    for name,d in build['fixed'].items():
        assert d==(read(I/'evidence/stack-bridge.json')['sha'] if name=='cm1'
                   else lock['binaries'][name])
    for name,d in build['harness'].items():
        assert sha((C/name).read_bytes())==d,name
    for role,record in build['changed'].items():
        prev=read(I/'evidence/builds.json')[role]
        assert record['objects']==prev['objects'] and record['pin']==prev['pin']
    rows=[json.loads(t) for t in (C/'cases.jsonl').read_text().splitlines()]
    assert [r['key'] for r in rows]==list(KEYS)
    # Mutate in memory only. No additional encodes.
    def must_reject(change):
        d=copy.deepcopy(rows[0])
        change(d)
        try: check_case(d)
        except (KeyError,ValueError,AssertionError):return
        raise ValueError('invalid record accepted')
    must_reject(lambda d:d['auto'].pop())
    must_reject(lambda d:d['auto'].append(d['auto'][0]))
    must_reject(lambda d:d['auto'][0].update(restored='0'*64))
    must_reject(lambda d:d['auto'][1].update(declared=0))
    must_reject(lambda d:d['auto'][-1]['probe'][0].update(flag=9))
    must_reject(lambda d:d['forced'][0].update(rc=-3))
    must_reject(lambda d:d['forced'][-1].update(size=0))
    must_reject(lambda d:d['auto'][1]['block'].update(codec='24'))
    products=[]; cells=[]; effects=[]
    for r in rows:
        a,b,c=check_case(r)
        products.append(a); cells.extend(b); effects.extend(c)
    assert len(cells)==104 and len(effects)==30
    projected('router.csv',products,write)
    projected('forced.csv',cells,write)
    projected('stack.csv',effects,write)
    totals={k:sum(a[k] for a in products) for k in
            ('n','M7','M8','M9','R8','R08','P8','P9','G8','Q8','gate')}
    assert tuple(totals.values())==(216944,44693,49845,40906,49845,49845,43615,40814,43174,43135,5)
    print('C: 220 automatic records, 120 parity encodes, 104 forced settings',totals)
    print(Counter(c['status'] for c in cells))
    work=[]
    for a in ('M','P','G','Q'):
        runs=[r for c in rows for r in c['auto'] if r['arm']==a and r['t']==1 and r['level']==8]
        calls=[call for r in runs for call in r['calls']]
        probe_count=sum(len(r['probe']) for r in runs)
        hist=Counter(x['codec'] for x in calls)
        assert len(calls)==23 and sum(x['raw'] for x in calls)==332166
        assert hist['24']==(5 if a in ('G','Q') else 0)
        assert hist['18']+hist['66']+hist['24']==10
        work.append(dict(arm=a,observed_calls=len(calls),bytes_attempted=sum(x['raw'] for x in calls),
                   calls18=hist['18'],callsHB1=hist['66'],calls24=hist['24'],other=hist['32']+hist['27'],
                   declined=sum(x['size']==0 for x in calls),probes=probe_count,
                   hash_lookups=2034*probe_count,peak_declaration=max(r['declared'] for r in runs)))
    projected('work.csv',work,write)
    summary=[]
    for k in ('G_M','Q_P','P_M','Q_G'):
        ratio=[(totals[k[0]+'8']-r[k[0]+'8'])/(totals[k[2]+'8']-r[k[2]+'8']) for r in products]
        print(k,Counter((r[k]>0)-(r[k]<0) for r in products),
              'leave one out range',min(ratio),max(ratio))
        # Paired family resampling. Descriptive only for these hand-designed cases.
        rng=random.Random(7736164000)
        a,b=k[0]+'8',k[2]+'8'
        boot=[]
        for _ in range(5000):
            sample=rng.choices(products,k=len(products))
            boot.append(sum(r[a] for r in sample)/sum(r[b] for r in sample))
        boot.sort()
        summary.append(dict(comparison=k,candidate=totals[a],base=totals[b],delta=totals[a]-totals[b],
               ratio=round(totals[a]/totals[b],6),equal_mean=round(sum(r[a]/r[b] for r in products)/10,6),
               boot_low=round(boot[124],6),boot_high=round(boot[4874],6),
               omit_low=round(min(ratio),6),omit_high=round(max(ratio),6),
               worst=max(r[k] for r in products),worst_key=max(products,key=lambda r:r[k])['key']))
    projected('sensitivity.csv',summary,write)
    for k in ARMS:
        sub=[r for r in effects if r['arm']==k]
        if sub:
            print(k,sum(v['delta_plain'] for v in sub),sum(v['delta_tf'] for v in sub),
                  Counter(r['interaction'] for r in sub))

if __name__=='__main__':
    if not __debug__:raise RuntimeError('assertions required')
    audit(sys.argv[1:]==['--publish'])
