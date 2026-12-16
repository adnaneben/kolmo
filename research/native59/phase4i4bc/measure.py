"""Original development runner. DO NOT use for offline replay."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/measure.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from families import *
import sys,os,ctypes as ct,platform
H=D.parent/'phase4i'
sys.path.insert(0,str(H))
from lab import load,taps,buf,readbuf,unpack,sha,digest
T=Path(os.environ['T'])
L=T/'lib'
CAP=1<<30
E=D/'evidence'
def prep(old):
    v=json.loads((H/'evidence/builds.json').read_text())
    L.mkdir(exist_ok=True);E.mkdir(exist_ok=True);(T/'wire').mkdir(exist_ok=True)
    for arm in ['M','R','R0']:
        for mode in ['clean','trace']:
            name=arm+'-'+mode
            assert digest(old/name)==v[arm][mode]['sha']
            (L/name).write_bytes((old/name).read_bytes())
def run(x,a,l,t,k,aux=False):
    n=len(x); cap=2*n+4096
    h=sha(x)
    def enc(m):
        lib=load(L/(a+'-'+m))
        out=buf(cap)
        z=lib.i4_encode(x,n,out,cap,l,t,CAP,0,0)
        assert z>0,(a,l,t,k,z)
        return lib,readbuf(out,z)
    lib,f=enc('clean')
    diag,trace=enc('trace')
    assert trace==f
    calls,workers=taps(diag)
    z=len(f)
    custom=f[:4]==b'KPD2'
    if custom:
        assert a=='N' and l>=8
        _,sf=enc('scalar')
        assert sf==f
        (T/'wire'/f'{k}-{l}-{t}.d2').write_bytes(f)
        dec=lib.d2_decode
        dec.argtypes=[ct.c_void_p,ct.c_size_t,ct.c_void_p,ct.c_size_t,ct.c_uint64]
        dec.restype=ct.c_int64
        o=buf(n)
        assert dec(f,z,o,n,CAP)==n and readbuf(o,n)==x
        assert dec(f,z,o,n-1,CAP)<0 and dec(f,z,o,n,65535)<0
        assert dec(f[:-1],z-1,o,n,CAP)<0 and dec(f+b'!',z+1,o,n,CAP)<0
        for j in (4,16,z//2,z-1):
            assert dec(f[:j]+bytes([f[j]^8])+f[j+1:],z,o,n,CAP)<0
        assert all(unpack(load(L/(p+'-clean')),f,n,t,CAP)[0]<0 for p in ['M','R','R0'])
        flags='D2'; declared=65536;workers=1
    else:
        assert f[:4]==b'CZN1' and lib.i4_size(f,z)==z
        declared=lib.i4_decl(f,z)
        assert 0<declared<=CAP
        nb=int.from_bytes(f[20:24],'little')
        assert nb<=1+n//256
        assert struct.unpack_from('<Q',f,12)[0]==n
        assert 32+nb*16+sum(struct.unpack_from('<I',f,36+i*16)[0] for i in range(nb))==z
        flags=','.join('%d/%d'%(f[44+i*16],f[45+i*16]) for i in range(nb)) or '-'
        rc,y=unpack(lib,f,n,t,CAP)
        assert rc==n and y==x
        if a=='N':
            assert unpack(load(L/'M-clean'),f,n,t,CAP)==(n,x)
    model=[lib.d2_stat(i) for i in range(5)] if a=="N" else None
    return dict(n=n,model=model,source=h,arm=a,level=l,t=t,cap=cap,memory=CAP,restored=h,wire=sha(f),size=z,
        status='ok',route='periodic' if custom else 'stock',flags=flags,workers=workers,declared=declared,
        trace_equal=True,calls=[[int(r['codec']),r['raw'],r['size']] for r in calls])
def checklock():
    lock=json.loads((D/'LOCK.json').read_text())
    for root,group in [(D,'code'),(L,'libs')]:
        for k,v in lock[group].items():assert digest(root/k)==v,k
    assert lock['permit']=='one fresh development evaluation'
    assert os.environ.get('KBC_LOCK')==digest(D/'LOCK.json')
def measure(split,arms,start,end):
    assert split in ('dev','fresh')
    fresh=split=='fresh'
    if fresh:checklock()
    for r in [x for x in catalog() if x['split']==split][start:end]:
        key=r['key']
        raw=T/(key+'.raw')
        if not raw.exists():raw.write_bytes(make(r,unlock=fresh))
        x=raw.read_bytes()
        for a in arms.split(','):
            assert a in ('M','R','R0','N')
            out=T/(key+'.'+a+'.jsonl')
            done=[json.loads(l) for l in out.read_text().splitlines()] if out.exists() else []
            seen={(v['level'],v['t']) for v in done}
            with out.open('a') as g:
                for level in (9,8,10,7,1,2,3,4,5,6):
                    for t in (1,4,10):
                        if (level,t) in seen:continue
                        tag=T/(key+'.'+a+'.%s.%s.try'%(level,t))
                        tag.touch(exist_ok=False)
                        result=run(x,a,level,t,key)
                        row={**r,**result}
                        g.write(json.dumps(row,separators=(',',':'))+'\n')
                        g.flush()
                        done.append(row)
                assert len(done)==30 and all(len({v['wire'] for v in done if v['level']==z})==1 for z in range(1,11))
        print(key,len(x),arms,flush=True)
def collate(split):
    data=[]
    for r in catalog():
        if r['split']!=split:continue
        for a in ('M','R','R0','N'):
            v=[json.loads(x) for x in (T/(r['key']+'.'+a+'.jsonl')).read_text().splitlines()]
            assert len(v)==30
            data+=v
    (E/(split+'.jsonl')).write_text(''.join(json.dumps(x,separators=(',',':'))+'\n' for x in data))
if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    if sys.argv[1]=='prep':prep(Path(sys.argv[2]))
    elif sys.argv[1]=='collate':collate(sys.argv[2])
    else:measure(sys.argv[1],sys.argv[2],int(sys.argv[3]),int(sys.argv[4]))
