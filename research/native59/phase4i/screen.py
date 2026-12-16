"""Materialize development results once per cell, allow independent restart after a failed probe."""
# SPDX-License-Identifier: Apache-2.0
from lab import *

def sweep(d,split,start,end,kind):
    if split=='transfer':
        from locked import verify_lock
        verify_lock(d)
    assert split in ('dev','transfer')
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
        with state.open('a') as stream:
            def append(key,r):
                results[key]=r
                stream.write(encode(r))
                stream.flush()
            if kind=='direct':
                for key in ('18M','18R','18R0','28','32','24','E0','E1','E2','B','C0','C'):
                    if split=='transfer' and key in ('E2','C0'):continue
                    if key not in results:
                        append(key,direct(d,item,x,key))
            else:
                assert kind=='stock' or kind in ['I'+k for k in PINS]
                pins=list(PINS) if kind=='stock' else [kind]
                for pin in pins:
                    for level in [9,8,10,1,2,3,4,5,6,7]:
                        for rebuild in ([False,True] if pin=='M' else [False]):
                            digests=set()
                            for t in (1,4,10):
                                r=cell(item,x,pin,level,t,rebuild)
                                key=r['id']
                                if key not in results:
                                    if kind=='stock':
                                        row,frame=system(d,r,x)
                                    else:
                                        row,frame=system(d,r,x,policy=1,private=True,scalar=True)
                                        if level==9:
                                            from contrast import diagnose
                                            diagnose(d,r,x,row)
                                    append(key,dict(plan=r,obs=row))
                                digests.add(results[key]['obs']['wire'])
                            assert len(digests)==1,(r,digests)
        state.rename(dest)
        print('recorded',len(results),flush=True)

if __name__=='__main__':
    if not __debug__:raise RuntimeError('assertions required')
    d,split,start,end,kind=sys.argv[1:]
    sweep(Path(d),split,int(start),int(end),kind)
