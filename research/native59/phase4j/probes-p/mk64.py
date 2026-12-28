#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane P): new file, not Codex code. Test-input generator of lane P (lanes/P.md); not built.
"""The two 64 MiB inputs of lanes/R3-verify.md (finding 1), and sizes around them.
usage: mk64.py NAME OUT
  wa-LEN    webster followed by akiyo, cut at LEN bytes (the verifier's gen3.py big-LEN for LEN <= 87 MB)
  four16    16 MiB each of webster, akiyo, devstral, feather (64 MiB)
  four-LEN  the same four files, LEN/4 bytes each (LEN a multiple of 4)"""
import sys
C = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
W, A = C + "corpus/webster", C + "corpus/akiyo_cif.y4m"
D = C + "formats/weights/corpus/dev/real_devstral_vblk0.gguf"
F = C + "formats/columnar/corpus/dev/owid_co2.uncompressed.feather"
def rd(p, n): return open(p, "rb").read(n)
name, out = sys.argv[1], sys.argv[2]
if name.startswith("wa-"):
    n = int(name[3:]); data = (rd(W, n) + rd(A, n))[:n]
elif name == "four16" or name.startswith("four-"):
    n = 64 << 20 if name == "four16" else int(name[5:]); q = n // 4
    data = b"".join(rd(p, q) for p in (W, A, D, F))
else:
    sys.exit("unknown " + name)
assert len(data) == n
open(out, "wb").write(data)
