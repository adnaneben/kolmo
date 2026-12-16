"""Unscored transform diagnostics on the 12 exposed -8 flags 1, 2 and 4.
Recover the exact transformed bytes from stock and verify forced whole archives.
No change to any selected build or to the primary or transfer panel.
"""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/stack.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from lab import *
from make import FLAGS,shared,save
from locked import verify_lock

def bridge(d,root):
    file=d/'cm'/ 'kolmo.c'
    file.parent.mkdir()
    file.write_text('#include <kolmo.c>\nsize_t i4_cm(const uint8_t*s,size_t n,uint8_t*z,size_t cap){return cm_codec_compress(NULL,1,s,n,z,cap);}\n')
    meta=shared(d/'cm1',FLAGS,[file,root/'M/build/libkolmo.a'],['-I'+str(root/'M/src')])
    save(d,root,'stack-bridge',meta)

def helper(lib,name,res,*args):
    f=getattr(lib,name)
    f.restype=res
    f.argtypes=list(args)
    return f
def stock(d):return load(d/'M-clean')
def setcrc(d,h):
    crc=helper(stock(d),'kolmo_crc32c',c.c_uint32,c.c_uint32,P,N)
    q=bytes(h[:28])+bytes(h[32:48])
    struct.pack_into('<I',h,28,crc(0,q,len(q)))
def trial(d,arm,x,cap,header,raw):
    n=len(x)
    out=buf(cap)
    a=stock(d)
    private=arm in ('B','C','E1','E0')
    if private:
        z=load(d/arm).enc(x,n,out,cap-1)
        cid=50
    else:
        cid=int(arm)
        if cid==7:
            z=helper(c.CDLL(str(d/'cm1')),'i4_cm',N,P,N,P,N)(x,n,out,cap)
        elif cid==26:
            if header[45]:return dict(status="requires plain input",arm=arm)
            if not helper(a,'gr6_applies_pub',I,P,N)(x,n):
                return dict(status='not applicable',arm=arm)
            z=helper(a,'gr6_compress_pub',N,P,N,P,N)(x,n,out,cap)
        else:z=a.i4_direct(cid,1,x,n,out,cap,1)
    assert -3<=z<=cap
    info=dict(arm=arm,rc=z)
    h=bytearray(header)
    if private:h[:4]=b'KI41'
    body=readbuf(out,max(z,0))
    if private and body:
        assert refs[arm[0]](body,n)==x
        body=arm[0].encode()+body
    stored=not body or len(h)+len(body)>=52+len(raw)
    if stored:
        h=h[:52]
        h[45]=0
        h[48:52]=bytes(4)
        body=raw
    h[44]=0 if stored else cid
    h[11]=80  # charge the full 1 GiB admission ceiling for every diagnostic
    struct.pack_into('<I',h,36,len(h)+len(body)-48)
    setcrc(d,h)
    f=bytes(h)+body
    assert len(f)<=cap
    readers={}
    for role in (['IM-clean','IM-scalar','M-clean','R-clean','R0-clean'] if private else ['M-clean','R-clean','R0-clean']):
        rc,y=unpack(load(d/role),f,len(raw),1,1<<30)
        if private and not role.startswith('I'):assert rc<0
        else:assert rc==len(raw) and y==raw,(arm,len(raw),len(x),rc)
        readers[role]=rc
    return dict(info,status='stored' if stored else 'coded',wire=sha(f),size=len(f),readers=readers,restored=sha(raw))

def run(d):
    verify_lock(d)
    src=HERE/'evidence'
    plans={r['id']:r for r in map(json.loads,open(src/'manifest.jsonl')) if r['split']=='dev' and
           r['level']==8 and r['system']=='M' and r['t']==1 and r['mode']=='plain'}
    arms=['18','28','32','24','7','26','B','E0','E1','C']
    dest=d.parent/'stack.jsonl'
    done={r['id'] for r in map(json.loads,open(dest))} if dest.exists() else set()
    for o in map(json.loads,open(src/'observations.jsonl')):
        key=o['id']
        if key not in plans or key in done or not o['blocks']:continue
        b=o['detail'][0]
        if b['codec']!=18 or b['tflag'] not in [1,2,4]:continue
        r=plans[key]
        x=panel.generate(r['key'])
        cap=r['cap']
        a=stock(d);f=buf(cap)
        z=a.i4_encode(x,len(x),f,cap,8,1,r['memory'],0,0)
        frame=readbuf(f,z)
        assert sha(frame)==o['wire'] and sha(x)==r['source']
        at=b['coded_offset'];n=b['transformed'];out=buf(n)
        for pin in PINS:
            assert load(d/(pin+'-clean')).i4_direct(18,0,frame[at:],z-at,out,n,1)==0
            if pin=='M':y=readbuf(out,n)
            assert readbuf(out,n)==y
        if b['tflag']==4:assert n<=len(x)+len(x)//8+16384
        basic=bytearray(frame[:52]);basic[48:52]=bytes(4);basic[45]=0
        result=dict(id=key,source=sha(x),source_n=len(x),transformed=sha(y),n=n,cap=cap,
                    flag=b['tflag'],meta=at-52,control=o['wire'])
        for label,data,header in [('plain',x,basic),('transform',y,frame[:at])]:
            result[label]=[trial(d,k,data,cap,header,x) for k in arms]
        with dest.open('a') as f:f.write(encode(result))
        print(key,flush=True)
if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    d,root=map(Path,sys.argv[1:3])
    if sys.argv[3:] == ['build']:bridge(d,root)
    else:run(d)
