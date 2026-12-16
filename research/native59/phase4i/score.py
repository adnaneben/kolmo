"""Recompute evidence, comparisons and one paired family resample. No codec runs."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/score.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from collections import Counter,defaultdict
import csv,json,random,sys,statistics as st
from pathlib import Path
from d import dashboard as dash
from a.panel import catalog
HERE=Path(__file__).resolve().parent
D=HERE/'evidence'
mixes={'doc':[1,2,3,7],'media':[5,6,8],'structured':[3,4,9,10],'backup':[11,12,13]}
def rows(path):
    with path.open() as f:
        for line in f:yield json.loads(line)
def write(folder,stem,L):
    with (folder/(stem+'.csv')).open('w',newline='') as f:
        w=csv.DictWriter(f,fieldnames=list(L[0]),lineterminator='\n')
        w.writeheader();w.writerows(L)
def pct(x):return round(x,7)
def describe(pairs):
    cats=defaultdict(list)
    for r in pairs:cats[r['category']].append(r['size']/r['base_B'])
    A=sum(r['base_B'] for r in pairs);B=sum(r['size'] for r in pairs)
    deltas=[r['delta'] for r in pairs]
    ratio=lambda X:sum(x['size'] for x in X)/sum(x['base_B'] for x in X)
    first=pairs[0]
    rv=dict(split=first['split'],arm=first['arm'],control=first['control'],level=first['level'],t=first['t'],
        raw=sum(r['n'] for r in pairs),control_B=A,wire=B,delta=B-A,wins=sum(i<0 for i in deltas),
        ties=deltas.count(0),losses=sum(i>0 for i in deltas),worst=max(deltas),best=min(deltas),
        total=pct(B/A),family=pct(st.mean(r['size']/r['base_B'] for r in pairs)),
        category=pct(st.mean(st.mean(y) for y in cats.values())))
    for name,keys in mixes.items():
        rv[name]=pct(ratio([r for r in pairs for _ in range(3 if r['category'] in keys else 1)]))
    if rv['level']==9 and rv['t']==1:
        rng=random.Random(43317)
        sims=sorted(ratio(rng.choices(pairs,k=len(pairs))) for _ in range(5000))
        rv.update(lo=sims[124],hi=sims[4874])
    else:rv.update(lo='',hi='')
    return rv
def run(out):
    out.mkdir(exist_ok=True,parents=True)
    M,O=D/'manifest.jsonl',D/'observations.jsonl'
    planned=dash.records(M);observed=dash.records(O)
    assert len(planned)==len(observed)==17352
    assert planned.keys()==observed.keys()
    core={};workers=Counter();wires={};retained=[];inversions=[];adverse=[];special=[]
    for m,o in zip(rows(M),rows(O),strict=True):
        assert m['id']==o['id']
        dash.check_plan(m);dash.check_observation(m,o)
        s,k,l,t,arm,mode=[m[a] for a in ['split','key','level','t','system','mode']]
        if o['status']!='ok':
            assert s=='size' and l==9 and m['memory']<1<<30 and o['reason']=='memory admission -12'
            retained.append(o['id'])
            continue
        assert o['trace_equal'] and 0<o['declared']<=m['memory'] and sum(o['costs'].values())==o['size']
        private=arm[0] in 'PIN'
        for pin in ['M','R','R0']:
            v=o['readers'][pin]
            if private:assert isinstance(v,int) and v<0
            else:assert v==m['source'] or (pin!='M' and v<0 and arm=='M')
        if private:
            assert o['readers']['scalar']==m['source']
            assert o['readers'][arm.replace('P','I',1)]==m['source']
        for b in o['blocks']:
            if private:assert not set(['5','18']).intersection([b['codec']]+b['leaves']+b['nested'])
        assert wires.setdefault((k,arm,l,mode,m['memory']),o['wire'])==o['wire']
        workers[s,arm,t,o['workers'] or 0]+=1
        if s not in ('dev','transfer'):continue
        assert m['memory']==1<<30 and m['cap']==2*m['n']+4096
        assert m['id']=='.'.join(map(str,(k,arm,l,t,mode,1<<30,'buffer')))
        assert (k,arm,l,t,mode) not in core
        core[k,arm,l,t,mode]=m,o
    def get(k,arm,l,t,mode='plain'):return core[k,arm,l,t,mode][1]
    effects=[];factor=[];summary=[];plan=[]
    extra={x['id']:x for x in rows(D/'contrasts.jsonl')}
    for s in ('dev','transfer'):
        grid=defaultdict(list)
        for x in catalog(s):
            k=x['id'];m=core[k,'M',9,1,'plain'][0]
            assert m['seed']==x['seed'] and m['split']==s
            for l in range(1,11):
                for t in (1,4,10):
                    M0=get(k,'M',l,t)
                    rebuild=get(k,'M',l,t,'rebuild')
                    special.append(dict(key=k,level=l,t=t,base=M0['size'],rebuild=rebuild['size'],
                        delta=rebuild['size']-M0['size'],identical=rebuild['wire']==M0['wire'],
                        blocks='|'.join(b['codec']+'/'+str(b['flag']) for b in rebuild['blocks'])))
                    for pin in ['M','R','R0']:
                        base=get(k,pin,l,t)
                        for a in dict.fromkeys(['PM','P'+pin]+(['I'+pin] if s=='dev' else [])):
                            r,cur=core[k,a,l,t,'plain']
                            assert (r['source'],r['n'])==(m['source'],m['n'])
                            u=cur['size'];v=base['size']
                            back=l>1 and get(k,a,l-1,t)['size']<u
                            orig=l>1 and get(k,pin,l-1,t)['size']<v
                            row=dict(split=s,key=k,category=x['category'],arm=a,control=pin,level=l,t=t,n=m['n'],
                                size=u,base_B=v,delta=u-v,ratio=pct(u/v),base_inverse=int(orig),
                                inverse=int(back),new_inverse=int(back and not orig),
                                declared=cur['declared'],stock_decl=base['declared'],observation=cur['id'])
                            effects.append(row);grid[a,pin,l,t].append(row)
                            if orig or back:inversions.append(row)
                            if u>v or back and not orig:adverse.append(row)
                        if s=='dev' and l==9 and t==1:
                            p=get(k,'P'+pin,l,t);i=get(k,'I'+pin,l,t)
                            picked=i['gate']!='pass'
                            router=extra[p['id']]['router_only'] if picked else base
                            assert router['restored']==m['source'] and router['trace_equal']
                            if not picked:assert p['wire']==i['wire']
                            fixed=p['size'];both=i['size'];old=base['size'];gx=router['size']
                            gain=1-fixed/old;g=1-both/gx
                            label='conflicts' if both>gx else 'amplifies' if g>=gain+.005 else 'absorbed' if g<gain/2 else 'stacks'
                            factor.append(dict(key=k,pin=pin,gate=i['gate'],stock=old,slot=fixed,
                                router_old=gx,both=both,gain=pct(gain),with_router=pct(g),label=label,
                                gate_effect=both-fixed,old_gate_effect=gx-old,interaction=both-fixed-gx+old))
                            for a,o in [('I'+pin,i),('P'+pin,p)]:
                                cmp=dash.compare(o)
                                plan.append(dict(key=k,arm=a,n=m['n'],size=o['size'],best=cmp.get('best_B'),
                                    regret=cmp.get('regret_B'),decision=cmp['comparison'],why=cmp.get('cause')))
        summary.extend(describe(L) for L in grid.values())
    for name,L in dict(effects=effects,losses=adverse,inversions=inversions,summary=summary,
                       factorial=factor,planner=plan,rebuild=special).items():write(out,name,L)
    write(out,'workers',[dict(split=s,arm=p,t=t,observed=w,cells=n) for (s,p,t,w),n in sorted(workers.items())])
    pairs=[];pri={}
    for r in rows(D/'primitive.jsonl'):
        k=r['key'];a=r['arm']
        m=core[k,'M',9,1,'plain'][0]
        assert (r['source'],r['n'],r['cap'])==(m['source'],m['n'],m['cap'])
        if r['status']=='ok':
            assert r['restored']==r['source'] and dash.digest(r['wire']) and set(r['readers'].values())=={r['source']}
        else:assert r['size']==None and r['status'] in ['unsupported','decline']
        assert (k,a) not in pri
        pri[k,a]=r
    assert len(pri)==39*12+26*10
    for (k,a),r in pri.items():
        for b in ['18M','18R','18R0']+(['E0'] if a in ('E1','E2') else [])+(['C0'] if a=='C' and r['split']=='dev' else []):
            if a==b:continue
            q=pri[k,b];u=r['size'];v=q['size']
            fallback=lambda n:min(n or r['n'],r['n'])
            pairs.append(dict(split=r['split'],key=k,arm=a,control=b,n=r['n'],raw=u,base=v,
              accepted_delta=u-v if u and v else '',charged=fallback(u),stock=fallback(v),
              delta=fallback(u)-fallback(v),status=r['status'],control_status=q['status']))
    write(out,'primitive-effects',pairs)
    print('Rows',len(planned),'admission refusals',len(retained),'paired effects',len(effects))
    print('Negative contrasts',len(adverse),'new inversions',sum(r['new_inverse'] for r in inversions))
    dash.render(M,O,out)
if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    run(Path(sys.argv[1]) if sys.argv[1:] else D)
