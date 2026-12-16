"""Generate a temporary replacement of the M compression translation unit.
Only the outer, single-segment, one-shot development adapter can emit KPD2.
"""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/overlay.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from measure import *
from make import change,trace,shared,scalar,FLAGS
import shutil,subprocess
def build():
    st=Path(os.environ['S'])/'M'
    m=json.loads((D/'matrix.json').read_text())['pins']['M']
    assert (st/'.commit').read_text().strip()==m
    for line in subprocess.check_output(['git','ls-tree','-r',m,'--','src']).decode().splitlines():
        info,name=line.split('\t')
        data=(st/name).read_bytes()
        assert hashlib.sha1(b'blob '+str(len(data)).encode()+b'\0'+data).hexdigest()==info.split()[-1]
    lib=st/'build/libkolmo.a'
    assert digest(lib)==json.loads((H/'checks/paths-build.json').read_text())['M']['lib']
    src=T/'native'
    shutil.copytree(st/'src',src,dirs_exist_ok=True)
    main=src/'kolmo.c'
    change(main,'#include "core/compress.c"', '''
extern int64_t d2_encode(const uint8_t*,size_t,uint8_t*,size_t,int);
extern void d2_reset(void);
static _Thread_local const uint8_t *outer;
static _Thread_local size_t outraw;
static _Thread_local int preset;
#include "core/compress.c"
int64_t i4_system(const uint8_t *x,size_t n,uint8_t *dst,size_t cap,const kolmo_params *a,int l,int policy) {
    if(policy || outer || n>(128u<<20) || a->mem_limit!=(1ULL<<30))return -1;
    d2_reset();
    preset=l;
    if(!(a->transforms & KOLMO_T_REBUILD)) {outer=x; outraw=n;}
    int64_t z=kolmo_compress(x,n,dst,cap,a);
    outer=NULL; outraw=0;
    return z;
}''')
    needle='J.jpg_on = p->mode >= KOLMO_ULTRA;'
    change(src/'core/compress.c',needle,'''
    if(outer && src==outer && n==outraw && nseg==1 && nb==1 && skind[0]==MK_DATA &&
       !J.img_on && !mp3_on && input_fd<0 && output_fd<0 && preset>=8 &&
       !plans[0].packed && !plans[0].fs && !plans[0].cmpz &&
       (plans[0].t==T_NONE || plans[0].t==T_REC || plans[0].t==T_SHUF ||
        (plans[0].t==T_KG && !plans[0].a && plans[0].b>0 && plans[0].b<=8))) {
        int64_t size=d2_encode(src,n,dst,cap,preset);
        if(size){ret=size;goto cleanup;}
    }
    '''+needle)
    rec={'M':m,'archive':digest(lib),'compiler':subprocess.check_output(['cc','--version']).decode(),
         'python':sys.version,'sqlite':sqlite3.sqlite_version,'cpu':platform.machine()}
    for mode in ['clean','scalar','trace']:
        if mode=='trace':trace(src)
        rec[mode]=shared(L/('N-'+mode),scalar() if mode=='scalar' else FLAGS,
                         [H/'service.c',main,D/'d2.c',lib],['-I'+str(src),'-DI4_ALT'])
    rec['binaries']={f.name:digest(f) for f in sorted(L.iterdir()) if f.is_file()}
    (D/'evidence/builds.json').write_text(json.dumps(rec,indent=1).replace(str(T),'$T').replace(str(st),'$S/M').replace(str(D.parent),'$research')+'\n')
if __name__=='__main__':build()
