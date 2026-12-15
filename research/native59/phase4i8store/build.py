"""Build the experimental translation unit using the audited main source export."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

D = Path(__file__).resolve().parent
H = D.parent / "phase4i"
sys.path.insert(0, str(H))
from make import FLAGS, change, digest, shared, trace  # noqa: E402

BODY = "cl = codec_compress(xp, codec, level, in, inlen, sl + meta, J->slot - meta); xp->final_coding = 0;"
STORE = "size_t tot = 4 + meta + cl;"
OUTER = "J.input_fd = input_fd; J.src = src; J.starts = starts; J.nb = nb; J.slot = slot_size((uint32_t)maxb, codec);"
HOOK = """if (J->store_receipt && l8_full_bwt && codec == C_BWT &&
            (cl == 0 || cl >= len) && !meta && !tflag && in == raw && inlen == len &&
            (pl.t == T_NONE || pl.t == T_WORD) && !mp3b && !J->img_on && J->aud_prof < 0) {
            size_t fallback = l8_store_trial(J->store_receipt, raw, len, sl, J->slot, cl, resv, J->xcap);
            if (fallback) {
                cl = fallback;
                codec = R_LZMA;
                memset(slot, 0, 4);
            }
        }
        """
ADAPTER = """
int64_t i4_system(const uint8_t *x, size_t n, uint8_t *out, size_t cap,
                  const kolmo_params *p, int level, int policy) {
    if (policy || store_outer) return -1;
    store_counters = (struct store_receipt){0};
    if (level == 8 && n >= 4096 && n < 65536 && !(p->transforms & KOLMO_T_REBUILD)) {
        store_outer = x;
        store_outer_size = n;
    }
    int64_t result = kolmo_compress(x, n, out, cap, p);
    store_outer = NULL;
    store_outer_size = 0;
    return result;
}
"""


def build(scratch, export, old):
    earlier = json.loads((H / "evidence/builds.json").read_text())
    pins = {arm: earlier[arm]["pin"] for arm in ("M", "R")}
    assert pins == {"M": "8e2d15029a09eebb9060f473a774c944774304c8",
                    "R": "ab747ee3a732ebac64b02edee31eacd9cd9f2f2a"}
    scratch.mkdir(exist_ok=False)
    stock = export / "M"
    for arm, pin in pins.items():
        assert (export / arm / ".commit").read_text().strip() == pin
        path = old / f"{arm}-clean"
        assert digest(path) == earlier[arm]["clean"]["sha"]
        shutil.copyfile(path, scratch / path.name)
    for item in subprocess.check_output(["git", "ls-tree", "-r", pins["M"], "--", "src"], text=True).splitlines():
        metadata, name = item.split("\t", 1)
        source = (stock / name).read_bytes()
        blob = hashlib.sha1(f"blob {len(source)}\0".encode() + source).hexdigest()
        assert blob == metadata.split()[-1], name
    archive = stock / "build/libkolmo.a"
    assert digest(archive) == earlier["M"]["archive"]

    src = scratch / "src"
    shutil.copytree(stock / "src", src)
    shutil.copyfile(D / "fallback.h", src / "store_fallback.h")
    main = src / "kolmo.c"
    change(main, '#include "core/blocks.c"', '#include "store_fallback.h"\n#include "core/blocks.c"')
    change(main, '#include "core/compress.c"', '#include "core/compress.c"\n' + ADAPTER)
    blocks = src / "core/blocks.c"
    change(blocks, "} job_t;", "    struct store_receipt *store_receipt;\n} job_t;")
    change(blocks, "int codec = J->codec, level =", "int l8_full_bwt = 0;\n        int codec = J->codec, level =")
    change(blocks, BODY, "l8_full_bwt = codec == C_BWT && in == raw && inlen == len;\n            " + BODY)
    change(blocks, STORE, HOOK + STORE)
    change(src / "core/compress.c", OUTER, OUTER + "\n"
           "    if (store_outer && src == store_outer && n == store_outer_size && nseg == 1 &&\n"
           "        nb == 1 && skind[0] == MK_DATA && input_fd < 0 && output_fd == -1 &&\n"
           "        codec == R_LZMA && level == 1 && !columns) J.store_receipt = &store_counters;")
    identities = {"pins": pins, "archive": digest(archive),
                  "compiler": subprocess.check_output(["cc", "--version"], text=True),
                  "baseline": {a: digest(scratch / f"{a}-clean") for a in pins}, "overlay": {}}
    for mode in ("clean", "trace"):
        if mode == "trace":
            trace(src)
        receipt = shared(scratch / f"S-{mode}", FLAGS,
                         [H / "service.c", main, archive], ["-I" + str(src), "-DI4_ALT"])
        receipt["command"] = (receipt["command"].replace(str(scratch), "$scratch")
                              .replace(str(export), "$export").replace(str(D.parent), "$research"))
        identities["overlay"][mode] = receipt
    return identities


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    dest, export, libraries = map(Path, sys.argv[1:])
    (dest.parent / "builds.json").write_text(json.dumps(build(dest, export, libraries), indent=2) + "\n")
