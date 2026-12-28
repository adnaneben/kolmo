#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# deepgen.py: model inputs whose shaped tree is deeper than LEAN_MAXD (21), for lane EL's "old path" proof.
#
# WHAT: writes COUNT strings OUTDIR/deep<k>.bin of N bytes (N >= SHAPE_MIN = 2^17, so the tree is shaped). Each is a
#       sequence of runs (length 1..4, a head never equal to the one before) whose heads follow weights that fall
#       by a factor R (1.64..1.84) per symbol in alphabetic order over a chain of C symbols, then stay flat over the next F
#       symbols: choose_depths()'s alphabetic bisection then cuts one heavy symbol off per level along the chain and
#       ends in a balanced subtree, so the deepest leaf is about C + log2(F). Seeds, R, C and F vary by k; the
#       resulting depth is read by elmaxd (probes-el/elmaxd.c), and only strings with 21 < maxd <= 24 are kept by
#       the caller. Deterministic (random.Random(k)).
# WHO:  Claude, 2026-12-26, lane EL (round 8). New file.
#
# Usage: deepgen.py OUTDIR COUNT N
import os, random, sys

def main():
    out, count, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    os.makedirs(out, exist_ok=True)
    for k in range(count):
        rnd = random.Random(k)
        r = 1.64 + 0.04 * (k % 6)  # above the golden ratio, the cut takes one chain symbol per level
        c = 12 + k % 9
        f = 64 + 24 * (k % 8)
        base = rnd.randrange(0, 256 - c - f) if 256 - c - f > 0 else 0
        syms, w = [], []
        for i in range(c):
            syms.append(base + i)
            w.append(r ** (c - i))
        for i in range(f):
            if base + c + i < 256:
                syms.append(base + c + i)
                w.append(1.0)
        if k % 2:  # the chain at the other end of the alphabet
            w.reverse()
        b = bytearray()
        prev = -1
        while len(b) < n:
            s = rnd.choices(syms, w)[0]
            if s == prev:
                continue
            b += bytes([s]) * rnd.randint(1, 4)
            prev = s
        open(os.path.join(out, 'deep%02d.bin' % k), 'wb').write(bytes(b[:n]))

main()
