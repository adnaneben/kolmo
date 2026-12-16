"""Matched transformation effects, all complete archives including stored escapes."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/stack_score.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
import sys
from score import D, rows, write, pct, Counter
from d.dashboard import digest
from pathlib import Path

def audit(folder):
    obs={r['id']:r['wire'] for r in rows(D/'observations.jsonl')}
    arms=[];pairs=[]
    for case in rows(D/'stack.jsonl'):
        assert case['control']==obs[case['id']] and digest(case['transformed'])
        parts={}
        for mode in ('plain','transform'):
            for r in case[mode]:
                size=r.get('size')
                if size:
                    assert digest(r['wire']) and r['restored']==case['source'] and size<=case['cap']
                    for key,rc in r['readers'].items():
                        if len(r['readers'])>3 and not key.startswith('I'):assert rc<0
                        else:assert rc==case['source_n']
                else:assert r['arm']=='26' and r['status'] in ('not applicable','requires plain input')
                parts[mode,r['arm']]=size
                arms.append(dict(key=case['id'],arm=r['arm'],mode=mode,flag=case['flag'] if mode=='transform' else 0,
                                 status=r['status'],size=size,rc=r.get('rc')))
        for arm in ['28','32','24','7','B','E0','E1','C']:
            b,t=parts['plain','18'],parts['transform','18']
            a,w=parts['plain',arm],parts['transform',arm]
            x,y=1-a/b,1-w/t
            label='conflicts' if w>t else 'amplifies' if y>=x+.005 else 'absorbed' if y<x/2 else 'stacks'
            pairs.append(dict(key=case['id'],flag=case['flag'],arm=arm,base=b,plain=a,base_transformed=t,
                transformed=w,delta_plain=a-b,delta_with=w-t,gain_alone=pct(x),gain_with=pct(y),label=label))
    assert len(pairs)==96 and len(arms)==240
    write(folder,'stack-cells',arms);write(folder,'stack-effects',pairs)
    print(Counter(r['status'] for r in arms))
    for k in ['B','E1','C']:
        choices=[r for r in pairs if r['arm']==k]
        print(k,Counter(r['label'] for r in choices),sum(r['delta_plain'] for r in choices),sum(r['delta_with'] for r in choices))
if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    audit(Path(sys.argv[1]) if len(sys.argv)>1 else D)
