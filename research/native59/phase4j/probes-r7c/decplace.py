#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Placement of the twelve specialised decoders (and dec_head,
# dec_task) in a bench binary: address, modulo 64 and 128, size, and the 16 KiB pages they cover; then the pages of
# every decoder-side and encoder-side function (fnsize.py's classification).
#   decplace.py BIN...
import subprocess, sys, re, os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
PAGE = 16384
NAMES = re.compile(r"^_dec_(lite|mix|fast|strong)(_lp|_lc)?$|^_dec_head$|^_dec_task$")
for b in sys.argv[1:]:
    out = subprocess.run(["nm", "-n", b], capture_output=True, text=True).stdout.split("\n")
    s = [(int(p[0], 16), p[2]) for p in (l.split() for l in out) if len(p) == 3 and p[1] in "tT"]
    print("==", os.path.basename(b))
    pages = set()
    for i, (a, n) in enumerate(s):
        if not NAMES.match(n):
            continue
        z = s[i + 1][0] - a if i + 1 < len(s) else 0
        p0, p1 = (a - 0x100000000) // PAGE, (a - 0x100000000 + z - 1) // PAGE
        pages.update(range(p0, p1 + 1))
        print("  %-16s %#x mod64 %3d mod128 %3d size %6d pages %d-%d" % (n, a, a % 64, a % 128, z, p0, p1))
    print("  pages of these %d functions: %d (%s)" % (sum(1 for _, n in s if NAMES.match(n)), len(pages),
          " ".join(map(str, sorted(pages)))))
