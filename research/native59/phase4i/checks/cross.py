"""Audit already recorded full-frame controls. This script cannot invoke a codec.
Usage: python3 -B checks/cross.py DIRECTORY_WITH_SCREEN_ROWS [dev|transfer]
"""
# SPDX-License-Identifier: Apache-2.0
import json,sys
from collections import defaultdict
from fractions import Fraction as F
from pathlib import Path
from statistics import mean

def req(ok,why):
    if not ok:
        raise ValueError(str(why))

def ratio(rows):
    # Consolidate files in one family, then weight categories independently.
    bycat=defaultdict(list)
    x=y=0
    for key,cat,a,b in rows:
        bycat[cat].append(F(a,b))
        x+=a
        y+=b
    req(set(bycat)==set(range(1,14)),'missing category')
    avg={k:mean(v) for k,v in bycat.items()}
    mixes=json.loads(Path(__file__).with_name("matrix.json").read_text())['sensitivity']
    tilt={k:sum(avg[c]*(3 if c in fav else 1) for c in avg)/(13+2*len(fav)) for k,fav in mixes.items()}
    return dict(candidate=x,stock=y,aggregate=x/y,delta=x-y,
                equal_family=float(mean(F(a,b) for _,_,a,b in rows)),
                equal_category=float(mean(avg.values())),
                tilted={k:float(v) for k,v in tilt.items()},
                worst=max([[a-b,key] for key,cat,a,b in rows]),
                wins=sum(a<b for key,cat,a,b in rows),ties=sum(a==b for key,cat,a,b in rows),
                losses={key:a-b for key,cat,a,b in rows if a>b})

def select(records,split):
    groups=defaultdict(dict)
    hashes={}
    for record in records:
        p=record['plan']
        if p['split']!=split or p['mode']!='plain' or p['level']!=9 or p['t']!=1 or p['path']!='buffer':
            continue
        arm=p['system']
        if arm not in ['M','R','R0','IM','IR','IR0','PM','PR','PR0']: continue
        a=record['obs']
        key=p['key']
        req(arm not in groups[key],('duplicate',key,arm))
        req(a['id']==p['id'] and a['status']=='ok' and a['trace_equal'],key)
        req(a['declared']<=p['memory'] and 0<a['size']<=p['cap'] and
            sum(a['costs'].values())==a['size'] and sum(b['raw'] for b in a['blocks'])==p['n'],key)
        req(len(bytes.fromhex(a['wire']))==32 and len(bytes.fromhex(p['source']))==32 and
            a['readers']['I'+arm[1:] if arm.startswith('P') else arm]==a['restored']==p['source'],key)
        if arm.startswith(('I','P')):
            req(a['readers']['scalar']==p['source'] and all(
                type(a['readers'][k]) is int and a['readers'][k]<0 for k in ('M','R','R0')),key)
        setting=[p[k] for k in ('category','source','n','device','memory','cap')]
        req(hashes.setdefault(key,setting)==setting,('mismatch',key))
        groups[key][arm]=(a['size'],a['wire'])
    count=39 if split=='dev' else 26
    req(len(groups)==count and len(set(r[1] for r in hashes.values()))==count,'family/hash count')
    per={k:sum(r[0]==k for r in hashes.values()) for k in range(1,14)}
    req(set(per.values())=={count//13},per)
    raw=sum(r[2] for r in hashes.values())
    scores={}
    expected=['PM']+(['IM'] if split=='dev' else [])
    for a,b in [(label,pin) for label in expected for pin in ('M','R','R0')]+[('PR','R'),('PR0','R0')]:
        if a in ('PR','PR0') and not any(a in x for x in groups.values()):
            continue
        pairs=[(key,hashes[key][0],g[a][0],g[b][0]) for key,g in sorted(groups.items())]
        scores[a+'-'+b]=ratio(pairs)
    return dict(split=split,families=count,raw=raw,scores=scores)

if __name__=='__main__':
    path=Path(sys.argv[1])
    split=sys.argv[2]
    req(split in ('dev','transfer'),'split')
    files=sorted(f for f in path.iterdir() if f.suffix in ('.stock','.IM','.PM','.PR','.PR0'))
    rows=(json.loads(s) for f in files for s in f.read_text().splitlines())
    print(json.dumps(select(rows,split),indent=2,sort_keys=True))
