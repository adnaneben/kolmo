"""Generate the test-only translation unit, no changes to the checkout."""
from hashlib import sha256
from pathlib import Path
import subprocess

root = Path(__file__).resolve().parents[4]
src = root/'src/algo'
out = root/'build/pdf-repeat'
pin = '8e2d15029a09eebb9060f473a774c944774304c8'
for name,digest in [('pdfflate.c','555d89c7a9505f6cee43f3d3a92f7232e5137ae5d977427df385a46d3915b893'),
                    ('pdfflate.h','8d7262d6e67211aa32fade20550d97d6a2cb16fd4a98e573c58e380206533356')]:
    data = (src/name).read_bytes()
    if sha256(data).hexdigest()!=digest or data!=subprocess.check_output(['git','show',pin+':src/algo/'+name],cwd=root):
        raise SystemExit('expected exact pinned source for '+name)

text=(src/'pdfflate.c').read_text()
def replace(old,new):
    global text
    if text.count(old)!=1: raise ValueError(old)
    text=text.replace(old,new)
replace('#include <string.h>','#include <string.h>\n#include "trace.h"')
replace('    w.ref = comp; w.refn = clen;', '    t.trials++;\n    w.ref = comp; w.refn = clen;')
replace('    static const int mem_order[9]', '    t.calls++;\n    static const int mem_order[9]')
replace('static size_t uvar_len(uint64_t v)', '#include "cache.h"\n#include "verify.h"\nstatic size_t uvar_len(uint64_t v)')
replace('    kolmo_pdfd_stats st;', '    repeat_cache cache={0};\n    kolmo_pdfd_stats st;')
replace('find_setting(ws, u, un, in + q, used, kinds, &sh, &set, &work)',
        'audit_lookup(&cache,in,q,ws,u,un,used,kinds,&sh,&set,&work)')
replace('    free(file.buf); free(recipe.buf); free(body.buf);',
        '    t.work=work; t.limit=work_max; t.waste=waste; t.layout=layout;\n    free(file.buf); free(recipe.buf); free(body.buf);')
symbols=['census','forward','inverse','inverse_into','inverse_into_mt','scratch']
private=''.join('#define kolmo_pdfd_'+f+' local_pdfd_'+f+'\n' for f in symbols)
restore=''.join('#undef kolmo_pdfd_'+f+'\n' for f in symbols)
out.mkdir(exist_ok=True,parents=True)
(out/'overlay.c').write_text(private+text+'\n'+restore+'#include "driver.h"\n')
