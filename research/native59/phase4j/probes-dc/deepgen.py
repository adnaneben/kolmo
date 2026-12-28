#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# deepgen.py: strings of exactly 25 distinct byte values (>= 128 KiB, so the encoder shapes its tree) for lane DC's
# deep-tree test: an encoder built with -DDC_DEEP (a test-only patch of choose_depths(), probes-dc/deep.sh) gives them
# a chain tree of depths 1..24, 24, deeper than LEAN_MAXD (21), so fast's decoder takes lane G's path (Node ins).
# WHO: Claude, 2026-12-26, lane DC (round 8). New file, test only.
#   deepgen.py OUTDIR
import os, random, sys
out = sys.argv[1]; os.makedirs(out, exist_ok=True)
for k in range(6):
    r = random.Random(k)
    syms = sorted(r.sample(range(256), 25)) if k % 2 else [10 * i for i in range(25)]
    n = [200000, 1 << 20, 3 << 20, 300000, 2 << 20, 700000][k]
    b = bytearray()
    while len(b) < n:
        if k < 2:   s = r.choice(syms)                                   # uniform
        elif k < 4: s = syms[min(24, int(r.expovariate(0.4)))]           # skewed to the first symbols
        else:       s = syms[24 - min(24, int(r.expovariate(0.3)))]      # skewed to the deep leaves
        b += bytes([s]) * (1 + int(r.expovariate(0.5)) if k >= 2 else 1)
    b = b[:n]
    for s in syms:                                                       # every one of the 25 present
        if s not in b: b[r.randrange(n)] = s
    open(os.path.join(out, "deep%d.b0" % k), "wb").write(b)
