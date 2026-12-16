"""Matched full-buffer arms. Every accepted archive has its own stock or private reader."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4h/system.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from importlib import import_module
import json
import os
from pathlib import Path
import subprocess as sp
import sys
from a import control
import panel
from direct import sha
import identity
# D160-1 (2026-12-16): every row records `exe`, the SHA-256 of the binaries that made it, and an
# existing row is reused only when they match (identity.py). Committed evidence predates this.

control.NAMES[50]='private'
systems=('M','R','R0')


def invoke(exe, data, n, level, t, enc, select=False):
    env={k:v for k,v in os.environ.items() if not k.startswith(('H4_','KOLMO_'))}
    if select:
        env['H4_SELECT']='1'
    cmd=[exe,'encode' if enc else 'decode','0',str(level),str(t),'0',str(n),str(len(data)),str(2*n+4096 if enc else n)]
    proc=sp.run(cmd,input=data,capture_output=True,env=env,check=True)
    info={'attempts':[]}
    for line in proc.stderr.decode().splitlines():
        tag,*values=line.split()
        if tag=='attempt':
            info['attempts'].append(list(map(int,values)))
        elif tag=='pick':
            info[tag]=list(map(int,values))
        else:
            assert tag in ('rc','declared') and len(values)==1,line
            info[tag]=int(values[0])
    assert info['rc']==(len(proc.stdout) if enc else 0), (cmd,info)
    return proc.stdout,info


def reference(a,block,wire):
    n=block['transformed']
    i=block['coded_offset']
    seg=wire[i:i+block['coded_bytes']]
    k=chr(seg[0])
    assert k in 'bej'
    y=import_module(k+'.ref').decode(seg[1:],n)
    for v in ['opt','portable']:
        exact=sp.check_output([a/'native'/v/'trial',k,str(n),str(len(seg)-1)],input=seg[1:])
        assert y==exact and sha(y)==sha(exact)
    block.update(tag=k,intermediate_sha=sha(y),costs=dict(tag=1,native=len(seg)-1))


def product(a,stock,key,x,arm,lev,t):
    path=a/stock
    n=len(x)
    suffix='2' if arm in ('Q2','T') else ''
    old=arm in ('Q','Q2')
    mode=('old' if old else 'opt')+suffix
    if arm=='P':
        assert 1<=lev<=10
    exe=path/mode
    args=(x,n,lev,t,True,arm!='P')
    f,record=invoke(exe/'clean',*args)
    ft,trace=invoke(exe/'trace',*args)
    assert ft==f and trace['declared']==record['declared']
    assert f[:4]==(b'CZN1' if old else b'K4N1')
    # Only the accounting parser expects conventional magic. Never alter a reader's input.
    detail=control.layout(b'CZN1'+f[4:],n)
    read={}
    restored,inv=invoke(exe/'clean',f,n,lev,t,False)
    assert restored==x and sha(restored)==sha(x)
    if not old:
        alt,_=invoke(path/('portable'+suffix)/'clean',*args)
        reader,_=invoke(path/('portable'+suffix)/'clean',f,n,lev,t,False)
        assert f==alt and reader==x and sha(reader)==sha(x)
        for b in detail['blocks']:
            assert b['codec'] not in [5,18]
            assert all(v['codec'] not in [5,18,50] for v in b.get('leaves',[]))
            if b['codec']==50:
                reference(a,b,f)
    for pin in systems:
        rc,y=control.decode(a,pin,f,n,t)
        if old:
            assert rc==0 and y==x and sha(y)==sha(x)
            read[pin]=sha(y)
        else:
            assert rc<0 and not y
            read[pin]=rc
    return dict(key=key,stock=stock,arm=arm,n=n,t=t,level=lev,cap=2*n+4096,memory=1<<30,
                size=len(f),source=sha(x),wire=sha(f),restored=sha(restored),stock_reads=read,
                trace=trace,clean_trace_equal=True,portable_equal=not old,**detail)


def binaries(a,stock,arm):
    old=arm in ('Q','Q2')
    suffix='2' if arm in ('Q2','T') else ''
    mode=('old' if old else 'opt')+suffix
    paths=[a/stock/mode/'clean',a/stock/mode/'trace']
    if not old:
        paths.append(a/stock/('portable'+suffix)/'clean')
        paths+=[p for p in (a/'native'/v/'trial' for v in ('opt','portable')) if p.exists()]
    return paths+[a/pin/'clean' for pin in systems]


def run(d,a,stage,keys):
    extended=stage=='coverage'
    for key in keys:
        seed,x=panel.generate(key)
        for lev,t in ([(8,1)]+([(9,4),(9,10)]+[(i,1) for i in [1,2,3,4,5,6,7,10]] if key in ('ties','events','offset','weights','arm','drift','dna','wav') else [])
                      if extended else [(9,1)]):
            for stock in systems:
                tag=f'{key}.{stock}.{lev}.{t}.0'
                original=json.loads((d/(tag+'.json')).read_text())
                assert original['source']==sha(x)
                for arm in (('P','Q','S','Q2','T') if stage=='fit' else ('P','Q2','T')) if lev==9 else ('P',):
                    dest=d/(tag+'.'+arm+'.product')
                    exe=identity.identity(d,binaries(a,stock,arm))
                    if identity.reuse(dest,exe):
                        continue
                    result=product(a,stock,key,x,arm,lev,t)
                    if t>1:
                        older=json.loads((d/f'{key}.{stock}.{lev}.1.0.{arm}.product').read_text())
                        assert older['wire']==result['wire']
                    result.update(seed=seed,stage=stage,base=original['size'],delta=result['size']-original['size'],exe=exe)
                    dest.write_text(json.dumps(result,sort_keys=True)+'\n')
                    print(key,stock,lev,t,arm,result['route'],result['size'],result['delta'],
                          result['trace'].get('pick'),flush=True)


if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    stage=sys.argv[3]
    run(Path(sys.argv[1]),Path(sys.argv[2]),stage,sys.argv[4:] or getattr(panel,stage))
