"""Generate an M-only temporary op-6 alternative. No change to stock source."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/a/overlay.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import sys, json, hashlib, subprocess as sp, os, shutil
D=Path(__file__).resolve().parent
H=D.parents[1]/'phase4i'
sha=lambda x:hashlib.sha256(x).hexdigest()
def rewrite(path,old,new):
    s=path.read_text()
    assert s.count(old)==1,old
    path.write_text(s.replace(old,new))

def build(source,prior,tmp,suffix):
    s=source/'M'
    prev=json.loads((H/'evidence/builds.json').read_text())
    pin=prev['M']['pin']
    assert (s/'.commit').read_text().strip()==pin
    for line in sp.check_output(['git','ls-tree','-r',pin,'--','src']).decode().splitlines():
        meta,f=line.split('\t',1)
        data=(s/f).read_bytes()
        assert hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()==meta.split()[-1],f
    lib=s/'build/libkolmo.a'
    assert sha(lib.read_bytes())==prev['M']['archive'],sha(lib.read_bytes())
    record=dict(pin=pin,archive=prev['M']['archive'],stock={})
    for p in ('M','R','R0'):
        z=sha((prior/(p+'-clean')).read_bytes())
        assert z==prev[p]['clean']['sha']
        record['stock'][p]=z
    src=tmp/(suffix+'-src')
    shutil.copytree(s/'src',src)
    for path in ['core/compress.c','core/decode.c','api/features.c','transforms/graph_typed.c']:
        p=src/path
        p.write_text(p.read_text().replace('"CZN1"','"KA41"').replace("'C', 'Z', 'N', '1'","'K', 'A', '4', '1'"))
    g=src/'transforms/graph.c'
    rewrite(g,'/* ---- decoder ---- */','''#include "img.h"
static int a_mode;
static size_t a_offer(codec_ctx *x, const uint8_t *raw, size_t len,
                      size_t w, unsigned c, size_t h, uint8_t *out, size_t cap) {
    size_t z=a_graph(x,a_mode,raw,len,w,c,h,out,cap);
    i4_log(810+a_mode,len,z,cap,(int)w);
    return z;
}
/* ---- decoder ---- */''')
    rewrite(g,'if (n >= 3 && p[0] == \'G\' && p[1] == 1) { const int f',
            """if(n>=2 && p[0]=='G' && p[1]=='A') return a_decode(p,n,out,len);
    if (n >= 3 && p[0] == 'G' && p[1] == 1) { const int f""")
    b=src/'core/blocks.c'
    rewrite(b,'kg_encode_img8(xp, C_BWT, 9, raw,','a_offer(xp, raw,')
    rewrite(b,'if (kz && kz < cur) {','i4_log(C_KIMG,len,kz,J->slot,0); if (kz && kz < cur) {')
    rewrite(b,'if (ci < 0) break;', 'if (ci < 0) break; i4_log(900,0,0,0,0);')
    m=src/'kolmo.c'
    m.write_text('#include <stddef.h>\nextern void i4_log(int,size_t,size_t,size_t,int);\n'+m.read_text()+"""
/* Single laboratory caller. Configure before dispatch, never interleave calls. */
void a_select(int mode,int scalar) { a_mode=mode; kolmo_force_c=scalar; }
size_t a_force(int mode,const uint8_t *x,size_t n,size_t W,unsigned C,size_t h,
               uint8_t *dst,size_t cap) {
    if (cap<n+52 || n>(1u<<20)) return 0;
    codec_ctx ctx={0};
    size_t z=a_graph(&ctx,mode,x,n,W,C,h,dst+52,cap-52);
    if (z) return ktf_wrap(x,n,(int)W,h,dst+52,z,dst);
    /* Exact paid raw fallback in the same one-block layout. */
    memset(dst,0,52);
    memcpy(dst,"KA41",4); dst[4]=KOLMO_MAX_VERSION; dst[5]=(uint8_t)KOLMO_FAST;
    dst[11]=kmem_code(blk_dec_floor(n));
    put64(dst+12,n); put32(dst+20,1); put32(dst+24,(uint32_t)n);
    put32(dst+32,(uint32_t)n); put32(dst+36,(uint32_t)(n+4));
    put32(dst+40,blk_sum(x,n));
    uint32_t hc=kolmo_crc32c(0,dst,28);
    put32(dst+28,kolmo_crc32c(hc,dst+32,16));
    memcpy(dst+52,x,n);
    return n+52;
}
""")
    flags= ['-O3','-mcpu=native'] if suffix=='native' else ['-O2','-fno-vectorize','-fno-slp-vectorize']
    cmd=['cc',*flags,'-ffp-contract=off','-dynamiclib','-fPIC','-I'+str(src),'-I'+str(D),
         str(H/'service.c'),str(m),str(lib),'-lm','-lpthread','-o',str(tmp/suffix)]
    r=sp.run(cmd,capture_output=True,text=True,env={k:v for k,v in os.environ.items() if not k.startswith('KOLMO_')})
    print(r.stderr)
    r.check_returncode()
    record.update(cmd=cmd,warning=r.stderr,compiler=sp.check_output(['cc','--version']).decode(),
                  sha=sha((tmp/suffix).read_bytes()))
    st=json.dumps(record,sort_keys=True,indent=2)
    for a,b in [(str(tmp),'$tmp'),(str(source),'$source'),(str(D.parents[1]),'$research')]:
        st=st.replace(a,b)
    (tmp/(suffix+'.json')).write_text(st+'\n')

if __name__=='__main__':
    if not __debug__:
        raise SystemExit('assertions required')
    build(*map(Path,sys.argv[1:4]),sys.argv[4])
