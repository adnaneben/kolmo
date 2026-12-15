"""Reconcile D diagnostics and optionally export a projection for phase4i/d/dashboard.py."""
# SPDX-License-Identifier: Apache-2.0
from collections import Counter
import csv
import io
import json
from pathlib import Path
import sys

from build import PINS, sha
from probe import control, events, line, load, cases, QUARANTINE

def projection(p,obs):
    k=p['type']
    category=5 if k in cases.IMAGES else 4 if k in cases.DB else 2 if k=='dump' else 3 if k in ['records','table'] else 1
    m=dict(id=p['id'],split=p['split'],key=k,category=category,kind=k,system=p['system'],
           level=p['level'],t=p['threads'],mode=p['mode'],path=p['path']+('/block='+str(p['block']) if p['block'] else ''),cap=2*p['raw']+4096,
           memory=p['cap'],device=p['device'],n=p['raw'],source=p['source'])
    blocks=[dict(codec=str(b['codec']),raw=b['raw'],flag=b['tflag'],
                 leaves=[str(x['codec']) for x in b.get('leaves',[])],
                 nested=[str(x['codec']) for x in b.get('nested',[])]) for b in obs['blocks']]
    calls=[dict(codec=str(c),size=z,raw=n,outcome=None)
           for c,l,n,cap,z in obs['trace'].get('call',[])]
    eligible=set()
    for e in obs['events']:
        name=e['route']
        if e['outcome']!='bypassed':
            eligible.add(name)
        calls.append(dict(codec=name,raw=blocks[e['block']]['raw'],size=e['size'],outcome=e['outcome']))
    for i,z,cur in obs['trace'].get('cmi',[]):
        eligible.add('17')
        calls.append(dict(codec='17',raw=blocks[i]['raw'],size=z,
                          outcome='selected' if blocks[i]['codec']=='17' else 'rejected' if z else 'declined'))
    alt=obs.get('alternative')
    alts=[]
    if alt:
        cause={'D_NO_IMG':'KIMG competition','D_NO_SQL':'SQLite competition','D_PLAIN':'planned transform vs plain'}[alt['arm']]
        alts.append(dict(arm=alt['arm'],cause=cause,wire=alt['wire'],restored=alt['restored'],size=alt['archive']))
    o=dict(id=p['id'],status='ok',size=obs['archive'],wire=obs['wire'],restored=obs['restored'],
           workers=obs['workers'],blocks=blocks,calls=calls,eligible=sorted(eligible),alternatives=alts)
    return m,o

def distinct(path):
    lst=load(path)
    data={r['id']:r for r in lst}
    assert len(lst)==len(data)
    return data

def check_frame(p,r):
    assert len(r['wire'])==64 and r['restored']==p['source']
    assert sum(r['costs'].values())==r['archive']>0
    assert r['archive']==32+16*len(r['blocks'])+sum(x['comp'] for x in r['blocks'])
    assert sum(b['raw'] for b in r['blocks'])==p['raw']
    assert r['route']==','.join(control.NAMES[b['codec']]+'/t'+str(b['tflag']) for b in r['blocks'])
    assert set(r['readers'])==set(PINS)
    for system,res in r['readers'].items():
        assert res==p['source'] or (system!=p['system'] and isinstance(res,int) and res<0)
    for b in r['blocks']:
        if b['codec']==31:
            assert p['level']>=9 and p['raw']>=131072 and b['raw']>65536
        if b['codec']==53:
            assert p['system']=='M' and p['mode']=='rebuild' and p['level']==10
            assert b['nested']

def verify(out,export=None):
    plans=distinct(out/'plan.jsonl')
    results=distinct(out/'rows.jsonl')
    assert len(plans)==117 and set(plans)==set(results)=={cases.key(x) for x in cases.specs()}
    builds=json.loads((out/'builds.json').read_text())
    for arm in ('M','R'):
        assert builds[arm]['pin']==PINS[arm]
    for arm in ('san','dri'):
        assert builds[arm]['source']==sha(Path(__file__).with_name('dri.c').read_bytes())
    arms=Counter()
    totals=Counter()
    teams={}
    eligible=[]
    doc=io.StringIO()
    writer=csv.writer(doc,lineterminator='\n')
    writer.writerow('id stage target events bytes route owners alternative alt_bytes regret_B pct_best source_row'.split())
    rawlines={r['id']:i for i,r in enumerate(load(out/'rows.jsonl'),1)}
    for key,p in plans.items():
        obs=results[key]
        if p['type'] in QUARANTINE:
            assert obs['stage']=='pending' and p['raw'] is None and p['source'] is None
            writer.writerow([key,'pending',p['target'],obs['reason']]+['']*7+[rawlines[key]])
            totals['pending']+=1
            continue
        assert p['mode']=='plain' or p['system']=='M'
        assert obs['stage']=='valid' and p['raw']==obs['raw'] and obs['source']==p['source']
        check_frame(p,obs)
        log=obs['trace']
        assert obs['diagnostic']==obs['wire'] and 1<=obs['workers']<=p['threads']
        assert obs['events']==list(events(p,obs,log))
        if p['target']=='word':
            # Word probes are planner events. Attribute them to a single block only.
            assert len(obs['blocks'])==1 and len(log.get('word',[]))<=1
        for a,b,hi,threshold,decision in log.get('probe',[]):
            assert threshold in (85,99) and (100*a < threshold*b)==bool(decision)
        for i,w,ch,ov,phase,off in log.get('overlap',[]):
            assert 0<=phase<w and (ov>65536)==any(x[0]==i for x in log.get('kimg',[]))
        for e in obs['events']:
            arms[(e['route'],e['outcome'])]+=1
        totals['valid']+=1
        totals['bytes']+=obs['raw']
        totals['selected31']+=sum(b['codec']==31 for b in obs['blocks'])
        totals['selected17']+=sum(b['codec']==17 for b in obs['blocks'])
        totals['selected53']+=sum(b['codec']==53 for b in obs['blocks'])
        totals['selected6']+=sum(b['tflag']==6 for b in obs['blocks'])
        if p['type']=='gate' and p['level']==9:
            teams.setdefault(p['system'],{})[p['threads']]=obs['wire']
        alt=obs.get('alternative',{})
        if alt:
            check_frame(p,alt)
            best=min(obs['archive'],alt['archive'])
            delta=obs['archive']-best
            assert obs['regret']==delta and obs['pct_best']==100*delta/best
            totals['compared']+=1
            totals['compared_bytes']+=obs['raw']
            totals['regret_B']+=delta
            totals['missed']+=int(delta>0)
        else:
            assert 'regret' not in obs
        writer.writerow([key,'valid',p['target'],'+'.join(e['outcome'] for e in obs['events']),
                         obs['archive'],obs['route'],obs['workers'],alt.get('arm'),alt.get('archive'),
                         obs.get('regret'),obs.get('pct_best'),rawlines[key]])
        eligible.append(projection(p,obs))
    assert totals['pending']==6 and totals['valid']==111 and totals['compared']<=60
    assert set(teams)=={'M','R'}
    for t in teams.values():
        assert set(t)=={1,4,10} and len(set(t.values()))==1
    # Frozen observations. These are regression checks, never routing conditions.
    for arm in ('M','R'):
        def case(k,l=9,block=0):
            return results[cases.key((arm,k,l,1,'plain',block))]
        assert case('gate-minus')['route']=='GRAPH/t0'
        assert case('gate')['route']==case('gate-plus')['route']=='KIMG/t0'
        assert case('gate',8)['route']=='GRAPH/t0' and not case('gate',8)['trace'].get('kimg')
        assert case('gate',10)['route']=='CMI/t0' and case('gate',10)['trace']['kimg']
        for ov in (65535,65536,65537):
            trace=case('rain',block=ov+64)['trace']
            assert trace['overlap'][0][3]==ov and trace['overlap'][1][4]!=0
        assert not case('bmp24')['trace'].get('kimg')
        assert case('rain')['route']=='STORE/t0'
        assert case('dictionary',6)['blocks'][0]['tflag']==9
        assert case('multilingual',6)['trace']['probe'][0][3]==85
        assert case('dictionary')['trace']['probe'][0][-1]==1
        assert case('dictionary')['blocks'][0]['tflag']==0
        assert not case('xml-minus')['trace'].get('word') and case('xml')['trace']['word']
        assert case('dump',6)['archive'] < case('dump',8)['archive']
        assert case('table',6)['archive'] < case('table')['archive']
    for name in cases.DB:
        rb=results[cases.key(('M',name,10,1,'rebuild',0))]
        plain=results[cases.key(('M',name,10,1,'plain',0))]
        if name in ('reserved','incomplete'):
            assert rb['wire']==plain['wire'] and rb['route']!='SQLITE/t0'
        else:
            assert rb['route']=='SQLITE/t0' and rb['archive']<plain['archive']
            assert rb['alternative']['wire']==plain['wire']
            assert rb['blocks'][0]['nested'][0]['codec']==7
    leaves=load(out/'leaf.jsonl')
    assert [r['controls']['18']['delta'] for r in leaves]==[-1264,17,-39,1272]
    assert [r['controls']['14']['delta'] for r in leaves]==[-1877,17,-9,-5496]
    assert [r['type'] for r in leaves]==cases.LEAVES
    for a in leaves:
        assert a['residual']==a['decoded'] and a['source']==a['restored']
        assert a['n']+a['offset']==a['raw'] and a['header']==17
        assert a['raw_escape']==(a['archive']==17+a['n'])
        for name,c in a['controls'].items():
            assert not c['size'] or c['restored']==a['residual']
            assert c['delta']==a['archive']-min(c['size'] or a['n'],a['n'])
    if export is not None:
        export.mkdir()
        for i,label in enumerate(('manifest','observations')):
            (export/(label+'.jsonl')).write_text(''.join(line(item[i]) for item in eligible))
        (export/'summary.csv').write_text(doc.getvalue())
    else:
        assert (out/'summary.csv').read_text()==doc.getvalue()
    print(dict(totals))
    print(dict(arms))

if __name__=='__main__':
    assert __debug__
    verify(*map(Path,sys.argv[1:]))
