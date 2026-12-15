"""Build the read-only gate observer from the same pinned stock M source and objects."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
import shutil
import subprocess
import sys
from pathlib import Path

D = Path(__file__).resolve().parent
PREVIOUS = D.parent / "phase4i8store"
H = D.parent / "phase4i"
sys.path.insert(0, str(H))
from make import FLAGS, change, digest, shared  # noqa: E402

ORIGINAL_BODY = "cl = codec_compress(xp, codec, level, in, inlen, sl + meta, J->slot - meta); xp->final_coding = 0;"
ORIGINAL_OUTER = "J.input_fd = input_fd; J.src = src; J.starts = starts; J.nb = nb; J.slot = slot_size((uint32_t)maxb, codec);"
BODY_OBSERVATION = """elig_body.codec = codec;
            elig_body.raw_pointer = in == raw;
            elig_body.input_size = inlen;
            """ + ORIGINAL_BODY + "\n            elig_body.output_size = cl;"
BLOCK_OBSERVATION = """elig_block_end(J->eligibility, i, elig_body, len, in, raw, inlen, codec, cl, meta, tflag,
                       pl.t, mp3b, J->img_on, J->aud_prof, resv, J->slot, J->xcap);\n        """
WRAPPER = """
int64_t i4_system(const uint8_t *x, size_t n, uint8_t *out, size_t cap,
                  const kolmo_params *p, int level, int policy) {
    if (policy || elig_request) return -1;
    memset(&elig_probe, 0, sizeof(elig_probe));
    elig_probe.wrapper = (struct elig_wrapper){
        .policy_zero = !policy, .no_reentry = !elig_request, .preset_8 = level == 8,
        .size_min = n >= 4096, .size_max = n < 65536, .rebuild_off = !(p->transforms & KOLMO_T_REBUILD),
    };
    elig_armed = elig_probe.wrapper.preset_8 && elig_probe.wrapper.size_min &&
                 elig_probe.wrapper.size_max && elig_probe.wrapper.rebuild_off;
    elig_request = x;
    elig_length = n;
    int64_t result = kolmo_compress(x, n, out, cap, p);
    elig_request = NULL;
    elig_length = 0;
    elig_armed = 0;
    return result;
}
"""


def build(dest, export, original):
    lock = json.loads((PREVIOUS / "LOCK.json").read_bytes())
    prior = json.loads((PREVIOUS / "evidence/builds.json").read_bytes())
    dest.mkdir(exist_ok=False)
    for name, expected in lock["libraries"].items():
        candidate = original / name
        assert digest(candidate) == expected, name
        shutil.copyfile(candidate, dest / name)

    pin = lock["pins"]["M"]
    assert (export / ".commit").read_text().strip() == pin
    for item in subprocess.check_output(["git", "ls-tree", "-r", pin, "--", "src"], text=True).splitlines():
        metadata, name = item.split("\t", 1)
        source = (export / name).read_bytes()
        assert hashlib.sha1(f"blob {len(source)}\0".encode() + source).hexdigest() == metadata.split()[-1], name
    archive = export / "build/libkolmo.a"
    assert digest(archive) == prior["archives"]["M"]
    src = dest / "src"
    shutil.copytree(export / "src", src)
    shutil.copyfile(D / "probe.h", src / "store_eligibility.h")
    main = src / "kolmo.c"
    change(main, '#include "core/blocks.c"', '#include "store_eligibility.h"\n#include "core/blocks.c"')
    change(main, '#include "core/compress.c"', '#include "core/compress.c"\n' + WRAPPER)
    blocks = src / "core/blocks.c"
    change(blocks, "} job_t;", "    struct elig_probe *eligibility;\n} job_t;")
    change(blocks, "int codec = J->codec, level =", "struct elig_body elig_body = {.codec = -1};\n        int codec = J->codec, level =")
    change(blocks, ORIGINAL_BODY, BODY_OBSERVATION)
    change(blocks, "size_t tot = 4 + meta + cl;", BLOCK_OBSERVATION + "size_t tot = 4 + meta + cl;")
    change(src / "core/compress.c", ORIGINAL_OUTER, ORIGINAL_OUTER + "\n"
           "    J.eligibility = elig_job_begin(src, n, nseg, nb, skind[0], input_fd, output_fd, codec, level, columns, MK_DATA);")
    report = shared(dest / "A-stock", FLAGS, [H / "service.c", main, archive], ["-I" + str(src), "-DI4_ALT"])
    report["command"] = report["command"].replace(str(dest), "$scratch/lib").replace(str(export), "$export/M")
    report["command"] = report["command"].replace(str(D.parent), "$research")
    return {"pins": lock["pins"], "previous_lock_sha256": digest(PREVIOUS / "LOCK.json"),
            "compiler": subprocess.check_output(["cc", "--version"], text=True),
            "main_archive": digest(archive), "libraries": dict(lock["libraries"], **{"A-stock": report["sha"]}),
            "observer": report}


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    dest, stock, previous = map(Path, sys.argv[1:])
    (dest.parent / "builds.json").write_text(json.dumps(build(dest, stock, previous), indent=2) + "\n")
