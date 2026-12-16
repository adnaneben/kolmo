"""Supplemental range bridge extends the earlier laboratory input limit."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i4bc/e/path/bridge.py: refusing python -O; its checks are assert statements')
# SPDX-License-Identifier: Apache-2.0
from pathlib import Path
import json,subprocess,sys,hashlib
def sha(f):return hashlib.sha256(f.read_bytes()).hexdigest()
# Resolve against repository hierarchy. Source file stays intact.
src=Path(__file__).resolve().parents[3]/'phase4i'/'checks'/'range.c'
original=src.read_text()
check='((64u<<20)+1)'
assert original.count(check)==1
inits=json.loads((Path(sys.argv[1])/'build.json').read_text())
work=Path(sys.argv[2])
work.mkdir()
tmp=work/'admit.c'
tmp.write_text(original.replace(check,'((64u<<20)+173)'))
out={'original':sha(src),'override':sha(tmp)}
for pin in ('M','R','R0'):
    meta=inits[pin]
    lib=Path(sys.argv[3])/pin/'build'/'libkolmo.a'
    assert sha(lib)==meta['lib']
    args=['$OUT/admit.c' if s.endswith('/checks/range.c') else s for s in meta['command']]
    subprocess.run([x.replace('$STOCK',sys.argv[3]).replace('$OUT',str(work)) for x in args],check=True)
    out[pin]={'bridge':sha(work/(pin+'.dylib')),'library':sha(lib),'command':args}
(work/'admit.json').write_text(json.dumps(out,indent=2,sort_keys=True)+'\n')
