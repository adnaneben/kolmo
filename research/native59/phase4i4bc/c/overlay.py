"""Install one post-planning decision in scratch source copies, via 4I's private builder."""
# SPDX-License-Identifier: Apache-2.0
import json,sys,hashlib,shutil
from pathlib import Path
C=Path(__file__).resolve().parent
I=C.parents[1]/'phase4i'
sys.path.insert(0,str(I))
import private
from make import digest,change,run,PINS

# J->level==1 keeps a wide table's default -9 from being relabeled level 8.
HOOK="""if (!l8lz && J->level==1 && len>=4096 && len<65536 &&
                 inlen>=2048 && inlen<65536 &&
                 (tflag==0 || tflag==1 || tflag==2 || tflag==4)) {
                unsigned head_hits=bc_repeat_hits(in);
                unsigned tail_hits=bc_repeat_hits(in+inlen-1024);
                NOTE4(909,head_hits,tail_hits,inlen,tflag);
                if (head_hits>=255 && tail_hits>=255) l8lz=1;
            }
            """

def compile_gate(out,flags,inputs,includes):
    if out.name.endswith('-clean'):
        src=out.parent/(out.name.split('-')[0]+'-src')
        shutil.copyfile(C/'copy_probe.h',src/'copy_probe.h')
        change(src/'kolmo.c','#include "integrate.h"',
               '#include "integrate.h"\n#include "copy_probe.h"')
        before='if (!l8lz) { codec = C_BWT;'
        change(src/'core/blocks.c',before,HOOK+before)
    return base_compile(out,flags,inputs,includes)

base_compile=private.shared

def build(stock,out,build_role):
    assert build_role in ('OM','IM') and not (out/(build_role+'-src')).exists()
    out.mkdir(exist_ok=True,parents=True)
    prev=json.loads((I/'evidence/builds.json').read_text())['M']
    assert (stock/'M/.commit').read_text().strip()==PINS['M']==prev['pin']
    assert digest(stock/'M/build/libkolmo.a')==prev['archive']
    for row in run('git','ls-tree','-r',PINS['M'],'--','src').decode().splitlines():
        spec,name=row.split('\t')
        x=(stock/'M'/name).read_bytes()
        assert hashlib.sha1(b'blob '+str(len(x)).encode()+b'\0'+x).hexdigest()==spec.split()[-1]
    (out/'M.json').write_text(json.dumps(prev))
    private.shared=compile_gate
    private.build(out,stock,'M',build_role[0])

if __name__=='__main__':
    if not __debug__:raise RuntimeError("assertions required")
    build(Path(sys.argv[1]),Path(sys.argv[2]),sys.argv[3])
