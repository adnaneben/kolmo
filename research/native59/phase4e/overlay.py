# SPDX-License-Identifier: Apache-2.0
"""Substitute the three operations in fresh temporary Phase 4B sources."""
import hashlib
import sys
from pathlib import Path

base = Path(__file__).resolve().parent.parent / "phase4b"
dest = Path(sys.argv[1])
for name, digest, edits in [
    ("frame.c", "afe82460ada8cb51d729efe76807c1731ed826413a4e1857fc9f4d798a2cc405", [
        ("b->out[0]=stream[0];\n"
         "            for(unsigned i=1;i<n;i++) b->out[i]=(uint8_t)(stream[i]-stream[i-1]);",
         "e4_delta(stream,b->out,n);"),
        ("for(unsigned i=1;i<n;i++) b->out[i]=(uint8_t)(b->out[i]+b->out[i-1]);",
         "e4_restore(b->out,n);"),
    ]),
    ("copy.h", "5b7d6bf758863f2748da5186a6788018edc83372070e2c9fdc3c0dd5ee8408b0", [
        ("unsigned len=1;\n"
         "                while(len<n-i && x[back+len]==x[i+len]) len++;",
         "unsigned len=(unsigned)e4_prefix(x+back,x+i,n-i);"),
    ]),
]:
    data = (base / name).read_bytes()
    if hashlib.sha256(data).hexdigest() != digest:
        raise ValueError(f"Unexpected Phase 4B source {name}")
    text = data.decode()
    for old, new in edits:
        if text.count(old) != 1:
            raise ValueError(old)
        text = text.replace(old, new)
    with (dest / name).open("x") as f:
        f.write('#include "kernels.h"\n' + text)
