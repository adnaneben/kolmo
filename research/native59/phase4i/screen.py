"""Materialize development results once per cell, allow independent restart after a failed probe."""
# SPDX-License-Identifier: Apache-2.0
# E-m5 (2026-12-16): an attempt ledger (ledger.py) records each cell before its native
# call. Restart skips only cells with results and marks attempted cells without one as
# blocked instead of re-running them. The committed 4I evidence predates the ledger.
from lab import *
from ledger import Ledger, durable

def sweep(d,split,start,end,kind):
    if split=='transfer':
        from locked import verify_lock
        verify_lock(d)
    if split not in ('dev','transfer'):
        raise SystemExit(f'unknown split {split}')
    held=[]
    for item in panel.catalog(split)[start:end]:
        x=panel.generate(item['id'],locked=split=='transfer')
        directory=d.parent/'out'/split
        directory.mkdir(exist_ok=True,parents=True)
        dest=directory/(item['id']+'.'+kind)
        if dest.exists():
            print('retained',dest.name,flush=True)
            continue
        results={}
        state=dest.with_suffix('.'+kind+'.partial')
        if state.exists():
            for line in state.read_text().splitlines():
                r=json.loads(line)
                results[r.get('arm') or r['plan']['id']]=r
        print('starting',dest.name,len(x),flush=True)
        ledger=Ledger(dest.with_suffix('.'+kind+'.attempts'),results)
        blocked=[]
        with state.open('a') as stream:
            def due(key):
                if key in results:
                    return False
                if key in ledger.blocked:
                    blocked.append(key)
                    return False
                ledger.begin(key)
                return True
            def append(key,r):
                results[key]=r
                durable(stream,encode(r))
                ledger.done(key)
            if kind=='direct':
                for key in ('18M','18R','18R0','28','32','24','E0','E1','E2','B','C0','C'):
                    if split=='transfer' and key in ('E2','C0'):continue
                    if due(key):
                        append(key,direct(d,item,x,key))
            else:
                if not (kind=='stock' or kind in ['I'+k for k in PINS]):
                    raise SystemExit(f'unknown kind {kind}')
                pins=list(PINS) if kind=='stock' else [kind]
                for pin in pins:
                    for level in [9,8,10,1,2,3,4,5,6,7]:
                        for rebuild in ([False,True] if pin=='M' else [False]):
                            digests=set()
                            complete=True
                            for t in (1,4,10):
                                r=cell(item,x,pin,level,t,rebuild)
                                key=r['id']
                                if due(key):
                                    if kind=='stock':
                                        row,frame=system(d,r,x)
                                    else:
                                        row,frame=system(d,r,x,policy=1,private=True,scalar=True)
                                        if level==9:
                                            from contrast import diagnose
                                            diagnose(d,r,x,row)
                                    append(key,dict(plan=r,obs=row))
                                if key in results:
                                    digests.add(results[key]['obs']['wire'])
                                else:
                                    complete=False
                            if len(digests)>1 or (complete and len(digests)!=1):
                                raise SystemExit(f'team outputs differ: {r} {digests}')
        ledger.close()
        if blocked:
            held.append(dest.name)
            print('blocked',dest.name,'cells attempted without a result:',*blocked,flush=True)
            continue
        state.rename(dest)
        print('recorded',len(results),flush=True)
    if held:
        raise SystemExit(f'{len(held)} item(s) blocked by unfinished attempts, not re-run: {held}')

if __name__=='__main__':
    if not __debug__:raise RuntimeError('assertions required')
    d,split,start,end,kind=sys.argv[1:]
    sweep(Path(d),split,int(start),int(end),kind)
