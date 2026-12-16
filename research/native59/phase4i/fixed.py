"""Compare a fixed production planner and the failed experimental policy.
Ordinary-planner calls on misses are shared by definition. No repeated fit.
"""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/fixed.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
# E-m5 (2026-12-16): an attempt ledger (ledger.py) records each cell before it runs.
# Restart skips only cells with results and marks attempted cells without one as
# blocked instead of re-running them. The committed 4I evidence predates the ledger.
from lab import *
from ledger import Ledger, durable

def bounds(d,r,x,f):
    lib=load(d/('I'+r['system'][1:]+'-clean'))
    n,t,m=len(x),r['t'],r['memory']
    decl=lib.i4_decl(f,len(f))
    rc,y=unpack(lib,f,n,t,decl)
    assert rc<0 or y==x
    row={'declared_read':rc,'short_memory':unpack(lib,f,n,t,decl-1)[0]}
    for label,trial in [('cut',f[:-1]),('extra',f+b'x'),('checksum',f[:40]+bytes([f[40]^1])+f[41:])]:
        row[label]=unpack(lib,trial,n,t,m)[0]
    row['short_out']=lib.i4_decode(f,len(f),buf(n-1),n-1,t,m)
    assert all(row[k]<0 for k in ['cut','extra','checksum','short_out'])
    if f[44]==20 and f[45]==0:
        inner=f[52:]
        raw=int.from_bytes(inner[12:20],'little')
        rc,y=unpack(lib,inner,raw,t,m)
        assert rc==raw
        a,_=inspect(inner,raw)
        for b in a['blocks']:
            if b['codec']==50 and not b['tflag'] and len(a['blocks'])==1:
                assert b['intermediate']==sha(y)
        row['video']=dict(wire=sha(inner),source=sha(y),detail=a,arms=[
            direct(d,dict(id=r['key'],split='residual'),y,k) for k in
            ('18M','18R','18R0','24','E0','E1','C','B')])
    return row

def evaluate(d,split,pin):
    if split=='transfer':
        from locked import verify_lock
        verify_lock(d)
    directory=d.parent/'out'/split
    directory.mkdir(exist_ok=True,parents=True)
    held=[]
    for item in panel.catalog(split):
        key=item['id']
        name=directory/(key+'.P'+pin)
        if name.exists():continue
        dev=split=='dev'
        x=panel.generate(key,locked=not dev)
        auto={z['plan']['id']:z['obs'] for z in map(json.loads,
            (directory/(key+'.I'+pin)).read_text().splitlines())} if dev else {}
        state=name.with_suffix('.P'+pin+'.partial')
        done={z['plan']['id'] for z in map(json.loads,state.read_text().splitlines())} if state.exists() else set()
        ledger=Ledger(name.with_suffix('.P'+pin+'.attempts'),done)
        blocked=[]
        with state.open('a') as out:
            for l in [9,8,10,1,2,3,4,5,6,7]:
                for t in (1,4,10):
                    r=cell(item,x,'P'+pin,l,t)
                    if r['id'] in done:continue
                    if r['id'] in ledger.blocked:
                        blocked.append(r['id'])
                        continue
                    ledger.begin(r['id'])
                    z=auto.get(cell(item,x,'I'+pin,l,t)['id'])
                    aux={}
                    if z and z.get('gate','pass')=='pass':
                        o=dict(z,id=r['id'],shared=z['id'])
                    else:
                        o,f=system(d,r,x,'I'+pin,0,True,True)
                        if z:
                            if t==1:
                                fixed=next(a for a in z['alternatives'] if a['arm']=='fixed')
                                assert o['wire']==fixed['wire']
                                aux['router_only']=system(d,r,x,'O'+pin,1)[0]
                                o['alternatives']=[a for a in z['alternatives'] if a['arm']!='fixed']
                                o['alternatives'].append(dict(arm=z['gate'],cause='forced gated exit',
                                      **{k:z[k] for k in ('size','wire','restored','blocks')}))
                            if pin=='M' and t==1:aux['bounds']=bounds(d,r,x,f)
                        elif t==1 and l==9:
                            aux['bounds']=bounds(d,r,x,f)
                    durable(out,encode(dict(plan=r,obs=o,**aux)))
                    ledger.done(r['id'])
        ledger.close()
        if blocked:
            held.append(name.name)
            print('blocked',name.name,'cells attempted without a result:',*blocked,flush=True)
            continue
        rows=[json.loads(s) for s in state.read_text().splitlines()]
        assert len(rows)==30
        for l in range(1,11):
            assert len({a['obs']['wire'] for a in rows if a['plan']['level']==l})==1
        state.rename(name)
        print(name.name,flush=True)
    if held:
        raise SystemExit(f'{len(held)} item(s) blocked by unfinished attempts, not re-run: {held}')
if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    evaluate(Path(sys.argv[1]),sys.argv[2],sys.argv[3])
