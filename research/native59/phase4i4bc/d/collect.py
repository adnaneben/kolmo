"""One campaign, fresh diagnostic data only. Atomic individual wire retention for reader recovery."""
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import json, sqlite3, zlib
from hashlib import sha256
import subprocess
import sys
import traceback
from panel import HERE, ROOT, KINDS, make, plan
from bridge import PREV, PINS, ENV, sha
sys.path.insert(0,str(ROOT/'tests'))
import format_reference as fmt
import control

def h(data):
    return sha256(data).hexdigest()

def key(spec):
    return '-'.join(map(str,spec))

def put(path,obj):
    with path.open('x') as f:
        f.write(json.dumps(obj,sort_keys=True)+'\n')

def generate(d):
    assert len(set(plan()))==len(list(plan()))==384
    rows=[]
    for name in KINDS:
        f=d/(name+'.src')
        assert not f.exists()
        data=make(name)
        f.write_bytes(data)
        rows.append([name,len(data),h(data)])
    put(d/'panel.json',dict(sources=rows,py=sys.version.split()[0],sqlite=sqlite3.sqlite_version,
                            zlib=zlib.ZLIB_RUNTIME_VERSION,generator=sha(HERE/'panel.py'),
                            manifest=[key(x) for x in plan()]))

def probe(t):
    # Independent tuple-level interpretation of gate.h.
    table={}
    printable=short=long=0
    for r in range(8):
        for i in range(r*(len(t)//8),r*(len(t)//8)+512):
            printable+=t[i] in (9,10,13) or 32<=t[i]<=126
            prefix=t[i:i+3]
            addr=((int.from_bytes(prefix,'little')*2654435761)%(2**32))//(2**21)
            prior=table.get(addr,b'')
            short+=prior[:3]==prefix
            long+=prior==t[i:i+7]
            table[addr]=t[i:i+7]
    return [printable,short,long]

def call(exe,args,data):
    p=subprocess.run([str(exe),*map(str,args)],input=data,capture_output=True,env=ENV)
    f={}
    if p.returncode:raise RuntimeError((args,p.returncode,p.stderr[:500]))
    for line in p.stderr.decode().splitlines():
        name,*vals=line.split()
        assert name in ('rc','declared','switch','attempt','price') and name not in f
        f[name]=list(map(int,vals))
    return p.stdout,f

def layout(data,wire,read):
    nb=fmt.r32(wire,20)
    assert nb==1 and fmt.r32(wire,32)==len(data) and fmt.r32(wire,36)+48==len(wire)
    c,tf=wire[44:46]
    if c==58:
        assert wire[:5]==b'CZN1\x0c' and fmt.r64(wire,12)==len(data)
        assert fmt.crc32c(wire[:28]+wire[32:48])==fmt.r32(wire,28)
        assert fmt.khash64(data,0x637a6e31)&0xffffffff==fmt.r32(wire,40)
        assert not tf and not wire[10] and wire[48:52]==bytes(4)
    else:
        assert fmt.check_frame(wire,data)==nb
    out={'codec':c,'flag':tf,'size':len(wire),'wire':h(wire),'mem':fmt.memd_bytes(wire[11])}
    if c in (20,53,58):
        unit=wire[52:]
        n=fmt.r64(unit,12)
        assert 0<n<=64*len(data)+(1<<20)
        t=read(unit,n)
        assert fmt.check_frame(unit,t,True)==fmt.r32(unit,20)==1
        out.update(inner=unit[44],transform=unit[45],payload=len(unit),layout=h(t),
                   length=n,inner_mem=fmt.memd_bytes(unit[11]))
        if c==58:
            assert t[:4]==b'SRB1'
            rl,_=control.uv(t,4)
            need=out['inner_mem']+2*len(data)+len(t)+4*rl+(32<<20)
            assert need<=out['mem']
            out.update(recipe=rl,need=need)
            if n>=8192: out['counts']=probe(t)
    return out

def run(s,d,spec,source,tools):
    k,arm,lv,e,t=spec
    id=key(spec)
    base=d/id
    record=base.with_suffix('.json')
    if record.exists(): return
    data=(d/(k+'.src')).read_bytes()
    n=len(data)
    assert h(data)==source
    cap=2*n+4096
    trace=base.with_suffix('.trace')
    path=base.with_suffix('.wire')
    if not path.exists():
        first=base.with_suffix('.attempt')
        put(first,spec)
        wire,msg=call(tools[arm],['encode',0,lv,t,e,n,n,cap],data)
        put(trace,msg)
        path.write_bytes(wire)
    wire=path.read_bytes()
    msg=json.loads(trace.read_text())
    assert msg.pop('rc')==[len(wire)] and 52<=len(wire)<=cap
    def decode(reader,wire,n):
        raw,stat=call(tools[reader],['decode',0,lv,t,0,n,len(wire),n],wire)
        return stat['rc'][0],raw
    def read(unit,n):
        ret,raw=decode(arm,unit,n)
        assert ret==0 and len(raw)==n
        return raw
    readers={}
    for reader in dict.fromkeys([arm,*PINS]):
        ret,raw=decode(reader,wire,n)
        if ret==0:assert raw==data
        else:assert ret<0 and reader in ('R','R0') and arm not in PINS.keys()-{'M'} and not raw
        readers[reader]=ret
    info=layout(data,wire,read)
    assert msg.pop('declared')==[info['mem']] and 0<info['mem']<=1<<30
    if 'switch' in msg and info['codec']==58 and info['length']>=8192:
        assert msg['switch'][3:6]==info['counts']
    put(record,dict(id=id,case=k,arm=arm,level=lv,e=e,t=t,n=n,source=source,
                    restored=source,readers=readers,observations=msg,**info))

def collect(s,d,subset):
    p=json.loads((d/'panel.json').read_text())
    assert p['generator']==sha(HERE/'panel.py') and p['manifest']==[key(x) for x in plan()]
    digests={k:v for k,n,v in p['sources']}
    tools={k:s/k/'clean' for k in PINS}
    for arm in ('Gate','Clean','All'):
        tools[arm]=d/arm/'lab'
        meta=json.loads((d/(arm+'.json')).read_text())
        assert sha(tools[arm])==meta['lab'] and sha(HERE/'gate.h')==meta['gate']
        for k in PINS:assert sha(tools[k])==meta['stock'][k]
    for spec in plan():
        if spec[0] in subset:
            try:
                run(s,d,spec,digests[spec[0]],tools)
            except Exception:
                with (d/'failures.txt').open('a') as f:
                    print(key(spec),file=f)
                    traceback.print_exc(file=f)
                raise
    print('receipts',len(list(d.glob('*-*.json'))))

if __name__=='__main__':
    if not __debug__: raise RuntimeError('assertions required')
    d=Path(sys.argv[2]).resolve()
    if sys.argv[1]=='generate':
        generate(d)
    else:
        collect(Path(sys.argv[1]).resolve(),d,sys.argv[3:] or KINDS)
