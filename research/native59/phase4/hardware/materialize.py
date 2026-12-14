"""Emit a temporary model translation unit from the exact frozen Phase 3 source."""
from hashlib import sha256
from pathlib import Path
import sys

source = Path(__file__).resolve().parents[2] / "phase3/model/model.c"
data = source.read_bytes()
if sha256(data).hexdigest() != "da3d8a2182cc22934a60f546437b80c1b56dbbb63022a47b7144149c5cca37b7":
    raise SystemExit("Unexpected Phase 3 model, review changes before adapting it.")
prefix = """        uint8_t *p=memchr(q,x,live);
        unsigned index=p?(unsigned)(p-q):live++;
        w->at[i-first]=p?(uint8_t)index:0;
        memmove(q+1,q,index);
        q[0]=x;"""
source_text = data.decode("utf-8")
if source_text.count(prefix) != 1:
    raise SystemExit("Expected one positions() update.")
with Path(sys.argv[1]).open("x", encoding="utf-8") as output:
    output.write('#include "queue.h"\n')
    output.write(source_text.replace(prefix, "        w->at[i-first]=p4_promote(q,x,&live);"))
