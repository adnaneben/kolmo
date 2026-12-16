"""Reconcile complete cells without combining distinct systems or data splits."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/report.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import csv
import io
import json
from pathlib import Path
import random
import statistics
import sys
import panel

HERE=Path(__file__).resolve().parent
pins=('M','R','R0')


def load(d,k):
    return [json.loads(s) for s in (d/(k+'.jsonl')).read_text().splitlines()]


def metric(base,z,keys):
    delta=[b-a for a,b in zip(base,z)]
    count=len(base)
    rng=random.Random(43317)
    resamples=[]
    for _ in range(2000):
        s=rng.choices(range(count),k=count)
        resamples.append(sum(z[j] for j in s)/sum(base[j] for j in s))
    resamples.sort()
    return dict(n=count,baseline=sum(base),bytes=sum(z),ratio=round(sum(z)/sum(base),6),
                macro=round(statistics.mean(b/a for a,b in zip(base,z)),6),
                delta=sum(delta),wins=sum(x<0 for x in delta),losses=sum(x>0 for x in delta),
                ties=delta.count(0),worst=[keys[delta.index(max(delta))],max(delta)],
                largest_gain=[keys[delta.index(min(delta))],min(delta)],
                diagnostic_interval=[round(resamples[i],6) for i in (49,1949)])


def report(d):
    totals={}
    rows=[]
    losses=[]
    direct=load(d,'primitive')
    by={(r['key'],r['arm']):r for r in direct}
    assert len(direct)==len(by)==len(panel.fit)*6+len(panel.transfer)*5
    for split,keys in [('fit',panel.fit),('transfer',panel.transfer)]:
        controls=load(d,'controls-'+split)
        arms=load(d,'product-'+split)
        def lengths(a):
            return [data[k,a]['size'] for k in keys]
        data={(r['key'],r['arm']):r for r in controls}
        prod={(r['key'],r['stock'],r['arm']):r for r in arms}
        experiments=['P','Q','S','Q2','T'] if split=='fit' else ['P','Q2','T']
        assert len(arms)==len(prod)==len(experiments)*len(keys)*3
        assert len(controls)==len(data)==12*len(keys)-(6 if split=='fit' else 0)
        case=dict(system={},direct={},legacy_frames={a:sum(lengths(a)) for a in ('A','H','noMix')},
                  baseline={a:sum(lengths(a)) for a in pins},raw=sum(data[k,'M']['n'] for k in keys))
        for pin in pins:
            base=lengths(pin)
            summary={}
            for arm in experiments:
                selected=[prod[k,pin,arm] for k in keys]
                stats=metric(base,[r['size'] for r in selected],keys)
                trials=[a for r in selected for a in r['trace']['attempts']]
                tags=[b['tag'] for r in selected for b in r['blocks'] if 'tag' in b]
                stats.update(top_level_tags={k:tags.count(k) for k in 'bej'},attempts=len(trials),
                             refused_attempts=sum(a[-1]==0 for a in trials),
                             tried_input_bytes=sum(a[1] for a in trials))
                summary[arm]=stats
                for r in selected:
                    assert r['base']==data[r['key'],pin]['size']
                    if r['delta']>0:
                        losses.append([split,r['key'],pin,arm,9,1,r['base'],r['size'],r['delta']])
            # Oracle has a free selector only because all these complete frames
            # identify their decoder. It still pays the actual format cost.
            best=[min(prod[k,pin,a]['size'] for a in experiments if a in ('P','T','S')) for k in keys]
            summary['hindsight_private']=metric(base,best,keys)
            summary['regret_T']=summary['T']['bytes']-sum(best)
            summary['short_of_target']=sum(best)-98*sum(base)//100
            case['system'][pin]=summary
        for arm in ('CM','CR','C0'):
            eligible=[k for k in keys if data[k,arm]['size']]
            base=[data[k,arm]['size'] for k in eligible]
            result=dict(accepted=len(base),bytes=sum(base),
                        missing={k:data[k,arm]['route'] for k in keys if k not in eligible})
            for alt in ['b','c','d','e','j']+(['prefix'] if split=='fit' else []):
                pair=[k for k in eligible if by[k,alt]['size']]
                result[alt]=metric([data[k,arm]['size'] for k in pair],[by[k,alt]['size'] for k in pair],pair)
                result[alt]['unpaired']=[k for k in keys if k not in pair]
                result[alt]['all_raw_fallback']=sum(by[k,alt]['size'] or by[k,alt]['n'] for k in keys)
            case['direct'][arm]=result
        for k in keys:
            r=data[k,'M']
            t=prod[k,'M','T']
            def value(name):
                rec=data.get((k,name))
                return (rec['size'] or rec['route']) if rec else 'not tested'
            row=[split,k,r['n'],r['source'],r['route']]+[value(a) for a in (*pins,'CM','CR','C0','LM','HM','XM','A','H','noMix')]
            row+=[by[k,a]['size'] or 'decline' if (k,a) in by else '' for a in ['b','c','d','e','prefix','j']]
            row+=[prod.get((k,'M',a),{}).get('size','') for a in ['P','Q','S','Q2','T']]
            row+=[t['route'],t['delta'],prod[k,'R','T']['size'],prod[k,'R','T']['delta'],prod[k,'R0','T']['size'],prod[k,'R0','T']['delta']]
            rows.append(row)
        totals[split]=case
    extra=load(d,'controls-coverage')
    exp=load(d,'product-coverage')
    all_control=extra+load(d,'controls-fit')+load(d,'controls-transfer')
    all_product=exp+load(d,'product-fit')+load(d,'product-transfer')
    stock={(r['key'],r['arm'],r['level'],r['t']):r for r in all_control if r['arm'] in pins and not r['rebuild']}
    changed={(r['key'],r['stock'],r['level'],r['t'],r['arm']):r for r in all_product}
    assert len(exp)==32*3+8*3*(6+8)
    assert len(extra)==32*3+8*(3*10+1)
    for r in exp:
        k,p,l,t,a=[r[f] for f in ('key','stock','level','t','arm')]
        if r['delta']>0:
            losses.append(['coverage',k,p,a,l,t,r['base'],r['size'],r['delta']])
        if t>1:
            assert r['wire']==changed[k,p,l,1,a]['wire']
            assert stock[k,p,l,t]['wire']==stock[k,p,l,1]['wire']
    inversions=[]
    for (k,p,l,t),r in stock.items():
        if t!=1 or (k,p,l-1,t) not in stock:
            continue
        prev=stock[k,p,l-1,t]['size']
        b=changed[k,p,l,1,'T' if l==9 else 'P']['size']
        a=changed[k,p,l-1,1,'T' if l==10 else 'P']['size']
        if r['size']>prev or b>a:
            inversions.append(dict(key=k,pin=p,level=l,stock=r['size']-prev,trial=b-a))
    totals['coverage']=dict(stock=len(extra),product=len(exp),inversions=inversions)
    def table(header,body):
        out=io.StringIO()
        w=csv.writer(out,lineterminator='\n')
        w.writerow(header.split())
        assert all(len(row)==len(header.split()) for row in body)
        w.writerows(body)
        return out.getvalue()
    return {'summary.json':json.dumps(totals,indent=2,sort_keys=True)+'\n',
            'cases.csv':table('split key raw sha256 route_M M R R0 CM CR C0 LM HM XM A H noMix b c d e prefix j P Q S Q2 T route_T delta_M T_R delta_R T_R0 delta_R0',rows),
            'losses.csv':table('split key stock candidate level threads reference bytes excess',losses)}


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    d=Path(sys.argv[1]) if len(sys.argv)>1 else HERE/'evidence'
    for name,value in report(d).items():
        if len(sys.argv)>1:
            (d/name).write_text(value)
        else:
            assert (d/name).read_text()==value
    print('Verified frame comparisons, availability, family totals and losses.')
