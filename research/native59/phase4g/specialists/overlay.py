"""Make an isolated encoder TU. Pinned sources stay unchanged."""
import subprocess
import sys
from pathlib import Path

BASE = "8e2d15029a09eebb9060f473a774c944774304c8"
HERE = Path(__file__).resolve().parent
work = Path(sys.argv[1]).resolve()
src = work / "main" / "src"


def pinned(name):
    data = subprocess.check_output(["git", "show", BASE + ":src/" + name])
    if (src / name).read_bytes() != data:
        raise ValueError("source mismatch " + name)
    return data.decode()


def edit(data, old, new):
    if data.count(old) != 1:
        raise ValueError("anchor mismatch " + old)
    return data.replace(old, new)


pinned("plan/meta.c")
pinned("codecs/kcol.c")
compress = pinned("core/compress.c")
anchor = "static int kc_code_layout("
compress = edit(compress, anchor, '#include "same_cut.h"\n' + anchor)
loop = "    for (int k = 0; k < nq && !failed; k++) for (int cut = 0; cut < 2 && !failed; cut++)"
compress = edit(compress, loop, """    const int ncuts = kc_same_cut(t, tn) ? 1 : 2;
    for (int k = 0; k < nq && !failed; k++) for (int cut = 0; cut < ncuts && !failed; cut++)""")
# Only in this verification binary. An unmodified, separately linked stock
# driver cross-checks these observations and reads the resulting frames.
compress = edit(compress, "const int ncuts = kc_same_cut(t, tn)",
                "const int ncuts = skip_duplicates && kc_same_cut(t, tn)")
at = "    if (z < 0 && z != KOLMO_ERR_MEMORY)"
compress = edit(compress, at, """    trace_cut(q->mode, cut, q->mem_limit, tn, z, o);
""" + at)
(work / "compress_4g.c").write_text(compress)
(work / "kolmo_4g.c").write_text(edit(pinned("kolmo.c"), '#include "core/compress.c"',
                                      '#include "compress_4g.c"'))
