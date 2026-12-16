"""Offline consistency and evidence audit only. No encodings or input generation."""
# SPDX-License-Identifier: Apache-2.0
import csv
from io import StringIO
import json
from pathlib import Path
import sys
from panel import HERE, KINDS, plan
from bridge import PREV, PINS, sha
from collect import key

def readf(path):
    return json.loads(path.read_text())

def snapshot(d):
    meta=readf(d/'panel.json')
    info={a:readf(d/(a+'.json')) for a in ('Gate','All','Clean')}
    rows=[readf(d/(key(s)+'.json')) for s in plan()]
    assert len(list(d.glob('*.attempt')))==len(list(d.glob('*.wire')))==384
    for r in rows:
        assert r['wire']==sha(d/(r['id']+'.wire'))
    for v in info.values():
        v['cmd']=[s.replace(str(d),'<work>') if d.is_absolute() else s for s in v['cmd']]
        v['cmd']=['<stock>/M/'+s.rsplit('/M/',1)[1]
                  if '/M/' in s else s for s in v['cmd']]
    report={'inventory':readf(d/'inventory.json'), 'build':info, 'panel':meta,
            'caps':{'memory':1<<30,'wire':'2n+4096','device':'CPU','workers':'unknown'}}
    (HERE/'receipts.json').write_text(json.dumps(report,sort_keys=True,indent=2)+'\n')
    (HERE/'rows.jsonl').write_text(''.join(json.dumps(row,separators=(',',':'),sort_keys=True)+'\n'
                                         for row in rows))
    return report,rows

def check_meta(meta):
    assert meta['caps']=={'memory':1<<30,'wire':'2n+4096','device':'CPU','workers':'unknown'}
    assert meta['panel']['generator']==sha(HERE/'panel.py')
    assert meta['panel']['manifest']==[key(x) for x in plan()]
    assert len(meta['panel']['sources'])==12
    assert [x[0] for x in meta['panel']['sources']]==list(KINDS)
    stock=readf(PREV/'checks/a/build.json')
    for a in ('Gate','All','Clean'):
        v=meta['build'][a]
        assert v['pin']==PINS['M'] and v['arm']==a and v['gate']==sha(HERE/'gate.h')
        assert v['library']==stock['M']['stock']['files']['build/libkolmo.a']
        assert v['stock']=={k:stock[k]['stock']['files']['clean'] for k in PINS}
        assert ('-DD_ALL' in v['cmd'])==(a=='All')
        assert ('-DD_TRACE' in v['cmd'])==(a!='Clean')
    assert len({v['wrapper'] for v in meta['build'].values()})==1
    assert len({v['lab'] for v in meta['build'].values()})==3
    old=readf(PREV.parent/'phase4g/lineage.json')
    inv=meta['inventory']
    assert inv['main_files_checked']==len(old['file_history'])
    assert inv['claude'].keys()==old['routes'].keys()
    for k,rec in inv['claude'].items():
        route=old['routes'][k]
        assert rec['verified_blobs']==route['focal_blobs']
        assert rec['refs']==[route['original'],route['landed'],PINS['M']]
        assert rec['path']==route['focal']
    with (PREV/'checks/a/registry.csv').open() as f:
        symbols={(r['pin'],int(r['id'])):r['registry'] for r in csv.DictReader(f)}
    assert len(symbols)==69
    for k in PINS:
        assert inv['registries'][k]['pin']==PINS[k]
        assert {row[0]:row[1] for row in inv['registries'][k]['ids']}=={
            i:s for (p,i),s in symbols.items() if p==k}

def check(meta,rows):
    check_meta(meta)
    info={k:(n,digest) for k,n,digest in meta['panel']['sources']}
    bounds=readf(HERE/'boundaries.json')
    assert bounds['gate']==sha(HERE/'gate.h') and '-fsanitize=address,undefined' in bounds['flags']
    assert len(bounds['rows'])==17
    assert {(r[0],r[1]) for r in bounds['rows']}==(
        {(k,n) for k,(n,digest) in info.items()}|{('absence',n) for n in (0,1,8191,8192,8193)})
    for name,n,d,p,short,long,use in bounds['rows']:
        assert len(bytes.fromhex(d))==32
        if n==info[name][0]:assert d==info[name][1]
        if n<8192: assert p==short==long==0
        assert 4096>=short>=long>=0 and 4096>=p>=0
        assert use==int(10*p>=9*4096 and 10*short>=4096 and 10*long<=3*short)
    xs={}
    for spec,r in zip(plan(),rows,strict=True):
        k,a,l,e,t=spec
        assert r['id']==key(spec) and spec not in xs
        assert (r['case'],r['arm'],r['level'],r['e'],r['t'])==spec
        assert (r['n'],r['source'])==info[k] and r['source']==r['restored']
        assert 52<=r['size']<=2*r['n']+4096 and 0<r['mem']<=1<<30
        assert len(bytes.fromhex(r['wire']))==32
        if r['codec'] in (58,53):
            assert r['readers']['R']==r['readers']['R0']==-1
        else:
            assert r['readers']['R']==r['readers']['R0']==0
        assert set(r['readers'])==set(PINS)|{a}
        assert r['readers'][a]==r['readers']['M']==0
        assert all(rc==0 or rc<0 and arm in ('R','R0') for arm,rc in r['readers'].items())
        if r['codec'] in (58,53,20):
            assert r['size']==52+r['payload'] and r['inner_mem']<=r['mem']
            assert len(bytes.fromhex(r['layout']))==32
        if r['codec']==58:
            assert e and r['flag']==0
            assert r['need']==r['inner_mem']+2*r['n']+r['length']+4*r['recipe']+(32<<20)
            assert r['need']<=r['mem']
        obs=r['observations']
        if a not in ('Gate','All') or not e:assert not obs
        if 'attempt' in obs:
            rc,n=obs['attempt']
            assert (rc==0)==('price' in obs)
            if r['codec']==58:
                assert rc==0 and n==r['length']
                z,z9,reference,recipe=obs['price']
                assert min(cost for cost in (z,z9) if cost>0)==r['payload']
                assert r['size']<reference and recipe==r['recipe']
        if r['codec']==58 and a in ('All','Gate'):
            assert 'attempt' in obs
            assert ('switch' in obs)==(l==9)
        if 'switch' in obs:
            n,need,room,p,u,v,choose=obs['switch']
            assert l==9 and obs['attempt']==[0,n] and 0<=v<=u<=4096 and 0<=p<=4096
            use=n>=8192 and need<=room
            if not use:assert p==u==v==0
            assert choose==int(use and (a=='All' or (10*p>=9*4096 and 10*u>=4096 and 10*v<=3*u)))
            if r['codec']==58 and use:assert r['counts']==[p,u,v]
        if t>1:
            orig=xs[k,a,l,e,1]
            assert r['wire']==orig['wire'] and r['observations']==orig['observations']
        xs[spec]=r
    assert len(xs)==384
    def pick(arm,l=9,e=1):return xs[k,arm,l,e,1]
    def route(r):
        return str(r['codec'])+('/'+str(r['inner']) if 'inner' in r else '')
    scored=[]
    growth=[]
    for k in KINDS:
        m=pick('M')
        g=pick('Gate')
        f=pick('All')
        rc=pick('R',e=0)
        rc0=pick('R0',e=0)
        assert g['wire']==pick('Clean')['wire']
        for l in (8,9,10):
            assert pick('Gate',l,0)['wire']==pick('M',l,0)['wire']
            if l!=9:assert pick('M',l)['wire']==pick('Gate',l)['wire']
            for arm in ('M','Gate'):
                change=pick(arm,l)['size']-pick(arm,l,0)['size']
                if change>0:growth.append([k,arm,l,change])
        selected=g['observations'].get('switch',[0])[-1]
        assert g['wire']==(f if selected else m)['wire']
        if m['codec']==g['codec']==58: assert m['layout']==g['layout']
        x,y=pick('M',8)['size'],pick('M',10)['size']
        price=f['size']-m['size']
        scored.append(dict(case=k,raw=g['n'],R9=rc['size'],R09=rc0['size'],M9=pick('M',e=0)['size'],
           M8e=x,M9e=m['size'],MUe=y,Gate9e=g['size'],delta=g['size']-m['size'],All9e=f['size'],
           all_delta=price,regret=g['size']-min(m['size'],f['size']),switch=selected,
           m_route=route(m),gate_route=route(g),mem_delta=g['mem']-m['mem'],
           M_inv9=max(0,m['size']-x),Gate_inv9=max(0,g['size']-x),
           M_invU=max(0,y-m['size']),Gate_invU=max(0,y-g['size'])))
    totals={c:sum(r[c] for r in scored) for c in scored[0] if type(scored[0][c]) is int}
    report=dict(totals=totals,growth=growth,declines=sum(1 for r in rows for z in r['readers'].values() if z<0),
                reads=sum(len(r['readers']) for r in rows),nested=sum('layout' in r for r in rows))
    # Explicit regression witnesses and negative controls from this campaign.
    cases={r['case']:r for r in scored}
    assert [cases[k]['delta'] for k in ('signed','parcel','mix')]==[2537,-356,536]
    assert cases['weave']['delta']==0 and cases['weave']['all_delta']==530
    assert [r['case'] for r in scored if r['delta']!=0]==['signed','parcel','mix']
    assert [r['case'] for r in scored if r['Gate_inv9'] or r['Gate_invU']]==['absence']
    assert not growth and totals['delta']==2717 and totals['switch']==5
    assert xs['map','Gate',10,1,1]['codec']==53
    assert xs['map','Gate',10,1,1]['inner']==7
    assert xs['opaque','Gate',9,1,1]['observations']['attempt']==[1,0]
    assert xs['mix','Gate',9,1,1]['transform']==4 and xs['mix','M',9,1,1]['transform']==0
    table=StringIO()
    writer=csv.DictWriter(table,fieldnames=list(scored[0]),lineterminator='\n')
    writer.writeheader()
    writer.writerows(scored)
    return {'effects.csv':table.getvalue(),'summary.json':json.dumps(report,indent=2,sort_keys=True)+'\n'}

if __name__=='__main__':
    if not __debug__: raise RuntimeError('assertions required')
    if len(sys.argv)>1:
        meta,rows=snapshot(Path(sys.argv[1]))
    else:
        meta=readf(HERE/'receipts.json')
        rows=[json.loads(z) for z in (HERE/'rows.jsonl').read_text().splitlines()]
    for file,data in check(meta,rows).items():
        path=HERE/file
        if len(sys.argv)>1:path.write_text(data)
        else:assert path.read_text()==data
    print('D verified 69 source pairs, 384 complete receipts and all comparisons')
