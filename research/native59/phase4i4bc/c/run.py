"""Untimed generated single-block router and legal forced body comparisons."""
# SPDX-License-Identifier: Apache-2.0
import ctypes as ctypes
import hashlib,json,os,struct,sys
from pathlib import Path
from recipes import AUTO,ARMS,KEYS,generate
from overlay import C,I,digest,PINS
import lab
from lab import load,buf,readbuf,sha,unpack,encode
from stack import setcrc,helper

MEM=1<<30
PRIVATE=('P','Q')
def builds(d,o):
    lock=json.loads((I/'LOCK.json').read_text())
    old=json.loads((I/'evidence/builds.json').read_text())
    labels=['M-clean','M-trace','IM-clean','IM-trace','IM-scalar','R-clean','R0-clean','B']
    fixed={k:lock['binaries'][k] for k in labels}
    fixed['cm1']=json.loads((I/'evidence/stack-bridge.json').read_text())['sha']
    for k,v in fixed.items():
        assert digest(d/k)==v,k
    meta={role:json.loads((o/(role+'.json')).read_text()) for role in ('IM','OM')}
    for role,r in meta.items():
        assert r['pin']==PINS['M'] and old[role]['objects']==r['objects']
        for name in ('clean','trace','scalar'):
            if name in r:
                assert digest(o/(role+'-'+name))==r[name]['sha']
        assert digest(o/(role+'-src')/'copy_probe.h')==digest(C/'copy_probe.h')
    return dict(fixed=fixed,changed=meta,compiler=old['M']['compiler'],pins=PINS,
        harness={f:digest(C/f) for f in ['recipes.py','copy_probe.h','overlay.py','run.py','PLAN.md']})

def verify_frame(d,wire,x,t,private,also=None):
    table={}
    for role in [k+'-clean' for k in PINS]+(['IM-clean','IM-scalar'] if private else []):
        rc,y=unpack(load(d/role),wire,len(x),t,MEM)
        if private and not role.startswith('I'):
            assert rc<0
        else:
            assert rc==len(x) and y==x
        table[role]=rc
    if also:
        rc,y=unpack(also,wire,len(x),t,MEM)
        assert rc==len(x) and y==x
        table['own']=rc
    return dict(readers=table,restored=sha(x),wire=sha(wire),size=len(wire))

def auto(d,o,arm,level,t,x,cap):
    slot={'P':'IM','Q':'IM','G':'OM'}.get(arm,arm)
    base=o if arm in ('G','Q') else d
    def pack(lib):
        out=buf(cap)
        z=lib.i4_encode(x,len(x),out,cap,level,t,MEM,0,0)
        assert 52<=z<=cap
        return readbuf(out,z)
    a=load(base/(slot+'-clean'))
    f=pack(a)
    assert a.i4_size(f,len(f))==len(f)
    decl=a.i4_decl(f,len(f))
    assert 0<decl<=MEM
    extra={}
    if level==8 and arm in ('M','P','G','Q') and (arm!='P' or t==1):
        b=load(base/(slot+'-trace'))
        assert pack(b)==f
        calls,workers=lab.taps(b)
        eligible=[q for q in calls if q['codec']=='909']
        assert len(eligible)<=1
        extra=dict(calls=[q for q in calls if q['codec']!='909'],workers=workers,
                   probe=[dict(hits=[q['raw'],q['size']],n=q['cap'],flag=q['level']) for q in eligible],
                   trace_equal=True)
    if level==8 and t==1 and arm in ('P','Q'):
        assert pack(load(base/(slot+'-scalar')))==f
        extra['scalar_equal']=True
    layout,blocks=lab.inspect(f,len(x))
    assert len(blocks)==1
    r=dict(arm=arm,level=level,t=t,block=blocks[0],declared=decl,costs=layout['costs'],
           **extra,**verify_frame(d,f,x,t,arm in PRIVATE,a if arm in ('G','Q') else None))
    return r,f,layout['blocks'][0]

def forced(d,arm,x,cap,header,raw):
    n=len(x)
    out=buf(cap)
    a=load(d/'M-clean')
    N,P,U=lab.N,lab.P,lab.I
    if arm=='B':
        z=load(d/'B').enc(x,n,out,cap-1)
        cid=50
    elif arm=='L1':
        cid=24
        z=helper(a,'kolmo_klzma_compress_mt',N,P,N,P,N,U,U)(x,n,out,cap,1,1)
    elif arm=='7':
        cid=7
        z=helper(ctypes.CDLL(str(d/'cm1')),'i4_cm',N,P,N,P,N)(x,n,out,cap)
    elif arm=='26':
        cid=26
        if header[45]:return dict(status='requires plain input',arm=arm)
        if not helper(a,'gr6_applies_pub',U,P,N)(x,n):return dict(status='not applicable',arm=arm)
        z=helper(a,'gr6_compress_pub',N,P,N,P,N)(x,n,out,cap)
    else:
        cid=int(arm)
        z=a.i4_direct(cid,1,x,n,out,cap,1)
    assert z in (-3,0) or 0<z<=cap
    h=bytearray(header)
    body=readbuf(out,max(z,0))
    if arm=='B':
        h[:4]=b'KI41'
        if body:
            assert lab.refs['B'](body,n)==x
            body=b'B'+body if z+1<n else b''
    stored=not body or len(h)+len(body)>=52+len(raw)
    if stored:
        h=h[:52]
        h[45]=0
        h[48:52]=bytes(4)
        body=raw
    h[44]=0 if stored else cid
    h[11]=80
    struct.pack_into('<I',h,36,len(h)+len(body)-48)
    setcrc(d,h)
    f=bytes(h)+body
    assert len(f)<=cap
    return dict(arm=arm,rc=z,status=('stored' if stored else 'coded'),
                **verify_frame(d,f,raw,1,arm=='B'))

def reference(part):
    last={}
    hits=0
    for pos in range(1017):
        word=part[pos:pos+8]
        a,b=struct.unpack('<II',word)
        slot=((a*2654435761 ^ b*2246822519)>>23)&511
        hits+=last.get(slot)==word
        last[slot]=word
    return hits

def staged(d,key,x,cap,f,detail):
    if detail['codec']!=18 or detail['tflag'] not in (0,1,2,4):
        return dict(reason='no comparable selected block',forced=[])
    at=detail['coded_offset']
    n=detail['transformed']
    y=None
    for pin in PINS:
        out=buf(n)
        assert load(d/(pin+'-clean')).i4_direct(18,0,f[at:],len(f)-at,out,n,1)==0
        u=readbuf(out,n)
        if y is None:y=u
        assert y==u
    flag=detail['tflag']
    if flag==0:assert y==x
    if flag==4:assert n<=len(x)+len(x)//8+16384
    basic=bytearray(f[:52])
    basic[45]=0
    basic[48:52]=bytes(4)
    forced_rows=[]
    for labname,data,head in [('plain',x,basic)]+([('transform',y,f[:at])] if flag else []):
        for k in ARMS:
            r=forced(d,k,data,cap,head,x)
            forced_rows.append(dict(mode=labname,**r))
            print(key,labname,k,r['status'],r.get('size'),flush=True)
    return dict(transformed=sha(y),tn=n,meta=at-52,forced=forced_rows,
                hits=[reference(y[:1024]),reference(y[-1024:])] if 2048<=n<65536 else None)

def collect(d,o,key,dest):
    x=generate(key)
    n=len(x)
    cap=2*n+4096
    a=[]
    for arm,l,t in AUTO:
        r,f,b=auto(d,o,arm,l,t,x,cap)
        if (arm,l,t)==('M',8,1):
            wire,detail=f,b
        a.append(r)
        print(key,arm,l,t,r['block']['codec'],r['block']['flag'],len(f),r.get('probe'),flush=True)
    rec=staged(d,key,x,cap,wire,detail)
    (dest/key).write_text(encode(dict(key=key,n=n,cap=cap,source=sha(x),auto=a,**rec)))

if __name__=='__main__':
    if not __debug__:raise RuntimeError('assertions required')
    if any(k.startswith('KOLMO_') for k in os.environ):raise RuntimeError('ambient switches')
    d,o,dest=map(Path,sys.argv[1:4])
    dest.mkdir(exist_ok=True)
    meta=builds(d,o)
    if (dest/'builds.json').exists():assert json.loads((dest/'builds.json').read_text())==meta
    else:(dest/'builds.json').write_text(encode(meta))
    for k in sys.argv[4:]:
        assert k in KEYS and not (dest/k).exists()
        collect(d,o,k,dest)
