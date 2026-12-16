"""Untimed paired controls. Trial, worker and outcome facts remain separate."""
# SPDX-License-Identifier: Apache-2.0
import json
import os
from pathlib import Path
import subprocess
import sys
import cases
from build import sha
from a import control

QUARANTINE = {'pam','tiff'}

def line(d):
    return json.dumps(d,separators=(',',':'),sort_keys=True)+'\n'

def plan(spec,raw):
    system,k,level,threads,mode,block=spec
    target='31' if k in cases.IMAGES else '53' if k in cases.DB else 'word'
    n=None if raw is None else len(raw)
    return dict(id=cases.key(spec),system=system,split='diagnostic',type=k,
                size='S1',level=level,threads=threads,mode=mode,block=block,
                target=target,device='arm64-cpu',cap=cases.MEM,path='buffer',
                raw=n,source=None if raw is None else sha(raw),
                recipe='cases.generate('+repr(k)+')',rights='Apache-2.0',seed='cases.noise (SHAKE256) or deterministic literal')

def manifest(out):
    data={}
    with (out/'plan.jsonl').open('x') as f:
        for spec in cases.specs():
            k=spec[1]
            if k not in QUARANTINE and k not in data:
                data[k]=cases.generate(k)
                assert 4096 <= len(data[k]) < (1<<20), (k,len(data[k]))
            f.write(line(plan(spec,data.get(k))))

def invoke(exe,data,cell,alt=None,codec=0,decode=None):
    env={k:v for k,v in os.environ.items() if not k.startswith(('KOLMO_','D_'))}
    if alt:
        env[alt]='1'
    if cell['block']:
        env['D_BLOCK']=str(cell['block'])
    n=len(data)
    enc=decode is None
    buf=data if enc else decode
    cmd=[str(exe),'encode' if enc else 'decode',str(codec),str(cell['level']),str(cell['threads']),
         str(int(cell['mode']=='rebuild')),str(n),str(len(buf)),str(2*n+4096 if enc else n)]
    p=subprocess.run(cmd,input=buf,capture_output=True,env=env)
    if p.returncode:
        raise RuntimeError((cmd,p.returncode,p.stderr[-512:]))
    log={}
    owners=set()
    for row in p.stderr.decode().splitlines():
        name,*values=row.split()
        args=list(map(int,values))
        if name=='plan':
            owners.add(args.pop())  # process-local ids never reach the ledger
        log.setdefault(name,[]).append(args)
    rc=log.pop('rc')[0][0]
    if not codec:
        assert rc==len(p.stdout)>0
        log['block_owners']=len(owners) if owners else None
    return rc,p.stdout,log

def archive(stock,cell,data,frame):
    readers={}
    for arm in control.SYSTEMS:
        rc,raw=control.decode(stock,arm,frame,len(data),cell['threads'])
        if rc==0:
            assert raw==data and sha(raw)==cell['source']
            readers[arm]=sha(raw)
        else:
            assert arm!=cell['system'] and not raw
            readers[arm]=rc
    desc=control.layout(frame,len(data))
    for b in desc['blocks']:
        if b['codec']==53:
            child=frame[b['coded_offset']:b['coded_offset']+b['coded_bytes']]
            inner=control.layout(child,int.from_bytes(child[12:20],'little'))
            b['nested']=inner['blocks']
            b['nested_sha']=sha(child)
    return dict(route=desc['route'],blocks=desc['blocks'],costs=desc['costs'],
                readers=readers,restored=readers[cell['system']],wire=sha(frame),archive=len(frame))

def event(name,status,size,affected=0,index=0):
    return dict(route=name,outcome=status,size=size,affected=affected,nested=False,block=index)

def events(cell,frame,log):
    target=cell['target']
    blocks=frame['blocks']
    if target=='53':
        sel=blocks[0]['codec']==53
        ran=log.get('layout')
        trial=log.get('sqltrial')
        if sel:
            assert trial and trial[0][2]+52==frame['archive']
            yield event(target,'selected',frame['archive'],cell['raw'])
        elif not ran:
            yield event(target,'bypassed',0)
        elif trial and trial[0][2]>0:
            yield event(target,'rejected',trial[0][2]+52)
        else:
            yield event(target,'declined',0)
        return
    for i,b in enumerate(blocks):
        if target=='31':
            hit=[x for x in log.get('kimg',[]) if x[0]==i]
            if not hit:
                assert b['codec']!=31
                yield event(target,'bypassed',0,index=i)
                continue
            [(idx,z,cur,allocated)]=hit
            assert allocated and (0<z<cur)==(b['codec']==31)
            if 0<z<cur:
                assert b['coded_bytes']==z
                yield event(target,'selected',z,b['raw'],i)
            else:
                yield event(target,'rejected' if z else 'declined',z,index=i)
        else:
            word=log.get('word')
            if b['tflag']==9:
                assert word
                yield event(target,'selected',b['transformed'],b['raw'],i)
            elif word:
                z=max(0,word[0][1])
                yield event(target,'rejected' if z else 'declined',z,index=i)
            else:
                yield event(target,'bypassed',0,index=i)

def test(stock,tmp,cell):
    k=cell['type']
    if k in QUARANTINE:
        return dict(id=cell['id'],stage='pending',reason='Quarantined before generation for transfer-family separation')
    data=cases.generate(k)
    assert len(data)==cell['raw'] and sha(data)==cell['source']
    root=tmp/cell['system']
    _,clean,a=invoke(root/'clean',data,cell)
    _,trace,log=invoke(root/'trace',data,cell)
    assert clean==trace and a['declared']==log['declared']
    result=archive(stock,cell,data,clean)
    alt=None
    if cell['threads']==1 and not cell['block']:
        if k in cases.IMAGES and cell['level']==9 and log.get('kimg'):
            alt='D_NO_IMG'
        if k in cases.DB and log.get('layout',[[0,0]])[0][1]:
            alt='D_NO_SQL'
        if k in cases.TEXT and any(x[1]!=0 for x in log.get('plan',[])):
            alt='D_PLAIN'
    if alt:
        _,other,diag=invoke(root/'trace',data,cell,alt=alt)
        result['alternative']=dict(arm=alt,trace=diag,**archive(stock,cell,data,other))
        best=min(len(clean),len(other))
        result['regret']=len(clean)-best
        result['pct_best']=100*(len(clean)-best)/best
    return dict(id=cell['id'],stage='valid',raw=len(data),source=sha(data),trace=log,
                diagnostic=sha(trace),workers=log['block_owners'],events=list(events(cell,result,log)),**result)

def load(path):
    return [json.loads(x) for x in path.read_text().splitlines()]

def batch(stock,tmp,out,start,end):
    plans=load(out/'plan.jsonl')
    assert len(plans)==117
    dest=out/'rows.jsonl'
    done={x['id'] for x in load(dest)} if dest.exists() else set()
    with dest.open('a') as f:
        for planrow in plans[start:end]:
            assert planrow['id'] not in done
            try:
                row=test(stock,tmp,planrow)
            except Exception as e:
                with (out/'failures.jsonl').open('a') as bad:
                    bad.write(line(dict(id=planrow['id'],error=str(e))))
                raise
            f.write(line(row))
            f.flush()
            print(planrow['id'],row.get('route'),row.get('regret'))

if __name__=='__main__':
    assert __debug__
    if sys.argv[1]=='plan':
        manifest(Path(sys.argv[2]))
    else:
        batch(*map(Path,sys.argv[1:4]),*map(int,sys.argv[4:]))
