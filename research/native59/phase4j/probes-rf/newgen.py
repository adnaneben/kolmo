#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, test only, not codec code. Inputs whose two halves share a given fraction of
# their content (ROUND5 lane RF task: 1%, 10%, 50% and 100%, at 33, 48 and 64 MiB), from the public development corpus
# (corpus/) and a seeded PRNG; nothing under corpus-sealed-*.
#   python3 -I newgen.py list          names and sizes
#   python3 -I newgen.py NAME OUT      write input NAME
# First half A: segments of 4-256 KiB taken in turn from dickens, the fastq, xml and the log (no segment twice).
# Second half B: segments of 4-256 KiB in random order; a fraction f of B's bytes are segments copied from random
# places of A, the rest come from other files (webster, wide_test.csv, energy_test.csv, api.json, ooffice, x-ray), so
# B shares f of its content with A and nothing else.
import sys, random
C = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/"
M = 1 << 20
def rd(n): return open(C + n, "rb").read()

def build(n, f, seed):
    r = random.Random(seed)
    h = n // 2
    srcA = [rd(x) for x in ("dickens", "SRR835775.fastq", "xml", "loghub_all.log")]
    posA = [0] * len(srcA)
    A = bytearray(); k = 0
    while len(A) < h:
        s = srcA[k % len(srcA)]; L = r.randrange(4096, 262144)
        p = posA[k % len(srcA)]
        if p + L > len(s): p = 0  # wraps only if a file is exhausted (not reached at 32 MiB)
        A += s[p:p + L]; posA[k % len(srcA)] = p + L; k += 1
    A = bytes(A[:h])
    srcB = [rd(x) for x in ("webster", "wide_test.csv", "energy_test.csv", "api.json", "ooffice", "x-ray")]
    posB = [0] * len(srcB)
    B = bytearray(); shared = 0; k = 0
    while len(B) < n - h:
        L = r.randrange(4096, 262144)
        if shared < f * len(B) + 1 if f > 0 else False:
            p = r.randrange(0, h - L); B += A[p:p + L]; shared += L
        else:
            j = k % len(srcB); s = srcB[j]; p = posB[j]
            if p + L > len(s): p = 0
            B += s[p:p + L]; posB[j] = p + L; k += 1
    return A + bytes(B[:n - h])

INPUTS = [("share%d_%dM" % (int(f * 100), m), f, m * M) for m in (33, 48, 64) for f in (0.01, 0.10, 0.50, 1.0)]

if __name__ == "__main__":
    if sys.argv[1] == "list":
        for name, f, n in INPUTS: print(name, n)
        sys.exit(0)
    name, out = sys.argv[1], sys.argv[2]
    f, n = next((f, n) for nm, f, n in INPUTS if nm == name)
    data = build(n, f, 1000 + n // M + int(f * 100))
    assert len(data) == n
    open(out, "wb").write(data)
