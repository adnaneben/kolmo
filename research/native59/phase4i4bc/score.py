"""Offline effects, descriptive sensitivity and coverage. Never runs encoders."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/score.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import csv, random, json, statistics as st, math
from pathlib import Path
from collections import Counter
D=Path(__file__).resolve().parent
E=D/'evidence'
def rows(name):
    return list(map(json.loads,(E/name).read_text().splitlines()))
def csvout(file,data):
    with file.open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=data[0].keys(),lineterminator='\n')
        w.writeheader()
        w.writerows(data)
def sensitivity(selected):
    base=sum(x['base'] for x in selected)
    v=sum(x['new'] for x in selected)
    def ratio(group):
        return sum(x['new'] for x in group)/sum(x['base'] for x in group)
    def ci(groups):
        rng=random.Random(61404)
        pairs=[(sum(r['new'] for r in g),sum(r['base'] for r in g)) for g in groups]
        a=[]
        for _ in range(5000):
            p=rng.choices(pairs,k=len(pairs))
            a.append(sum(x for x,y in p)/sum(y for x,y in p))
        a.sort()
        return [a[124],a[4874]]
    cats=[[x for x in selected if x['category']==i] for i in range(1,14)]
    leave=[(v-x['new'])/(base-x['base']) for x in selected]
    odds={name:ratio(selected+[x for x in selected if x['category'] in group]*2)
          for name,group in [('documents',[1,2,3,7]),('media',[5,6,8]),('structured',[3,4,9,10]),('backup',[11,12,13])]}
    return dict(stock=base,candidate=v,ratio=v/base,change=v-base,max_file=max(x['new'] for x in selected),
      worst=max(x['delta'] for x in selected),wins=sum(x['delta']<0 for x in selected),ties=sum(x['delta']==0 for x in selected),
      losses=sum(x['delta']>0 for x in selected),family_mean=st.mean(x['new']/x['base'] for x in selected),
      category_mean=st.mean(ratio(g) for g in cats),family_ci=ci([[r] for r in selected]),category_ci=ci(cats),
      leave_one_range=[min(leave),max(leave)],mixes=odds)
def checks(primary,aux):
    bykey={(r['key'],r['arm'],r['level'],r['t']):r for r in primary+aux}
    data=[]
    for region,rs in [('dev',primary),('aux',aux)]:
        for x in rs:
            if x['arm']!='N':continue
            k,l,t=x['key'],x['level'],x['t']
            if x['route']=='periodic':
                _,z8,z9,zu,probe=x['model']
                assert zu<z9<=z8<=probe/8 and probe<x['n'] and x['size']==x['model'][l-7]
            for ctrl in (['M','R','R0'] if region=='dev' else ['M']):
                b=bykey[k,ctrl,l,t]
                def change(arm):
                    y=bykey.get((k,arm,l-1,t))
                    return None if y is None else max(0,bykey[k,arm,l,t]['size']-y['size'])
                i,j=change(ctrl),change('N')
                n=x['n']; c='S0' if n<4096 else 'S1' if n<1048576 else 'S2' if n<=67108864 else 'S3'
                bar=None
                if l==10 and x['route']=='periodic':bar=b['size']/x['model'][4]
                data.append(dict(panel=region,key=k,category=x.get('category',0),level=l,team=t,control=ctrl,n=n,bin=c,
                    base=b['size'],new=x['size'],delta=x['size']-b['size'],before=b['flags'],after=x['flags'],
                    route=x['route'],worker=x['workers'],old_inversion=i,now_inversion=j,
                    added=bool(j and i==0),worse=bool(j and j>i),stock_over_probe=bar))
    return data
def report(out):
    primary=rows('dev.jsonl')
    aux=rows('aux.jsonl')
    data=checks(primary,aux)
    csvout(out/'effects.csv',data)
    adverse=[r for r in data if r['delta']>0 or r['now_inversion'] or r['old_inversion'] or
        (r['stock_over_probe'] is not None and r['stock_over_probe']<=.125)]
    csvout(out/'adverse.csv',adverse)
    summary={}
    for l in [8,9,10]:
        for base in ['M','R','R0']:
            sub=[r for r in data if r['panel']=='dev' and r['level']==l and r['team']==1 and r['control']==base]
            summary[f'{base}/{l}']=sensitivity(sub)
    old=list(csv.DictReader((D.parent/'phase4i/evidence/effects.csv').open()))
    prior=[]
    for x in old:
        if (x['arm'],x['control'],x['t'],x['level'],x['split'])==('PM','M','1','8','transfer'):
            prior.append(dict(key=x['key'],base=int(x['base_B']),new=int(x['size']),delta=int(x['delta'])))
    assert len(prior)==26 and sum(x['new'] for x in prior)==47229 and sum(x['base'] for x in prior)==55450
    for x in prior:
        x['excluding_this_family_savings']=1-(47229-x['new'])/(55450-x['base'])
    csvout(out/'historical-8.csv',prior)
    (out/'sensitivity.json').write_text(json.dumps(summary,indent=1)+'\n')
    # Keep the two panels and the three controls distinct in the viewer.
    for name in ('dev','aux'):
        records=[x for x in data if x['panel']==name and x['control']=='M']
        print(name,len(records),Counter(x['bin'] for x in records),Counter(x['route'] for x in records),
             'increases',len([x for x in records if x['delta']>0]),'new inversions',len([x for x in records if x['added']]),
             'failed margin',len([x for x in records if (x['stock_over_probe'] or 1)<=.125]))
    compact=[list(x.values()) for x in data]
    payload=json.dumps([list(data[0]),compact],ensure_ascii=True,separators=(',',':'))
    assert '<' not in payload
    (out/'index.html').write_text((D/'dashboard.html.in').read_text().replace('@@DATA@@',payload))
if __name__=='__main__':report(E)
