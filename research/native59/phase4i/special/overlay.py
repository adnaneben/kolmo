"""Generate private translation units from the main export and 4G PDF policy."""
from hashlib import sha256
from pathlib import Path
import subprocess
import sys

here = Path(__file__).resolve().parent
prior = here.parents[1] / "phase4g/pdf"
main, work = map(Path, sys.argv[1:])
if not (work.is_absolute() and main.is_absolute()):
    raise ValueError("absolute paths required")
if (main / ".commit").read_text().strip() != "8e2d15029a09eebb9060f473a774c944774304c8":
    raise ValueError("wrong export")


def source(path, digest):
    data = (main / "src" / path).read_bytes()
    if sha256(data).hexdigest() != digest:
        raise ValueError(path)
    return data.decode()


def edit(s, old, new):
    if s.count(old) != 1:
        raise ValueError("ambiguous or missing anchor " + old)
    return s.replace(old, new)


# Pass the caller's census by reference and the maximum affordable PDX1
# size by value, without changing the public header or the final gates.
source("algo/pdfflate.h", "8d7262d6e67211aa32fade20550d97d6a2cb16fd4a98e573c58e380206533356")
kolmo = source("kolmo.c", "c83a54e30dcc3503d0b6aa638fe4297c9fa3dd1676a9c7c2ddec2e43145084e0")
compress = source("core/compress.c", "28ff25fbf0b7af28ef04dbd268c8a2736be4f575f2be71b33d72b42c98e0bdf0")
compress = edit(compress, "static int64_t pdf_compress_frame(", """int special_forward(
    const uint8_t *, size_t, const kolmo_pdfd_opts *, uint8_t **, size_t *,
    kolmo_pdfd_stats *, const kolmo_pdfd_kinds *, uint64_t);
static int64_t pdf_compress_frame(""")
compress = edit(compress, "int fr = kolmo_pdfd_forward(s, n, &o, &t, &tn, &st);",
                """const uint64_t fixed = (uint64_t)n + PDFD_SCRATCH_BASE + kmem_floor(q->mode);
    const uint64_t available = !xcap ? UINT64_MAX : xcap > fixed ? xcap - fixed : 0;
    int fr = special_forward(s, n, &o, &t, &tn, &st, &ck, available);""")
(work / "compress-special.c").write_text(compress)
(work / "kolmo-special.c").write_text(edit(kolmo, '#include "core/compress.c"',
                                          '#include "compress-special.c"'))

# Keep ordinary KReflate calls outside the allocation instrument's active interval.
krf = source("algo/kreflate.c", "107f055012c1340efd17952cb9fd874cbfff98ae189e7d781d3c6977393b3725")
(work / "krf.c").write_text(edit(krf, "#include <stdlib.h>", """#include <stdlib.h>
#define COUNT_REQUESTS
#include "requests.h"\n"""))

folder = work / "main/src/algo"
folder.mkdir(parents=True, exist_ok=True)
(folder / "pdfflate.c").write_bytes((main / "src/algo/pdfflate.c").read_bytes())
subprocess.run([sys.executable, "-B", prior / "overlay.py", work], check=True)
policy = (prior / "policy.h").read_text()
policy = edit(policy, "static int can_swap(", """#include "requests.h"
#include "admit.h"
static int can_swap(const kolmo_pdfd_kinds *caller, """)
policy = edit(policy, """    kolmo_pdfd_kinds ck;
    meters.extra_census++;
    kolmo_pdfd_census(in, n, opt->min_comp, NULL, &ck);
    return ck.streams == 2 && ck.flate == st->deflate_bytes + used;""",
              """    return confirm(caller, in, n, opt->min_comp, st->deflate_bytes + used);""")
policy = edit(policy, """    if (kolmo_reflate_zlib_analyse(p, used, &ko, &raw, &rawn, diff, &dn, &ku, NULL) != KRF_OK)
        return 0;""", """    speculative.active = 1;
    int status = kolmo_reflate_zlib_analyse(p, used, &ko, &raw, &rawn, diff, &dn, &ku, NULL);
    speculative.active = 0;
    if (status != KRF_OK) return 0;""")
(work / "policy.h").write_text(policy)

code = (work / "overlay.c").read_text()
code = edit(code, "static int scan(", "static int scan(const kolmo_pdfd_kinds *caller, ")
code = edit(code, "can_swap(&state", "can_swap(caller, &state")
code = edit(code, "body.cap, max_layout)) {", """body.cap, max_layout) &&
            permit_search(in + q, n, q, used, un)) {""")
code = edit(code, "            if (find_setting(ws,", "            if ((find_setting(ws,")
code = edit(code, "policy == PROVED && terminal_diff", """policy == PROVED && permit_diff(n, q, used, un) &&
                 terminal_diff""")
code = edit(code, "&diff, &set))) {", """&diff, &set))) && permit_commit(n, q, used, un, &set)) {""")
code = edit(code, '#include "driver.c"', """int special_forward(const uint8_t *s, size_t n,
        const kolmo_pdfd_opts *opts, uint8_t **z, size_t *len, kolmo_pdfd_stats *st,
        const kolmo_pdfd_kinds *caller, uint64_t available) {
    admission.budget = available;
    int rc = scan(caller, s, n, opts, z, len, st);
    if (!rc) {
        meters.st = *st;
        meters.pdx = *len;
        meters.scratch = kolmo_pdfd_scratch(*z, *len, opts->codecs, NULL);
    }
    return rc;
}
#include "frame.c"\n""")
(work / "overlay.c").write_text(code)
