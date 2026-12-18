#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane P): new file, not Codex code. Measurement script of lane P (lanes/P.md); not built.
"""Are the two halves of an input related? For each file: K chunks of n/(64K) bytes per half (K = 8, at the centres of
K equal parts of the half), their order-0 histograms, and for every chunk of the second half the smallest L1 distance
(in 1/1000, 0 = same distribution, 2000 = disjoint) to any chunk of the first half. Prints the per-chunk minima and
their maximum and median. usage: halves.py FILE..."""
import sys
K = 8
def hist(b):
    h = [0] * 256
    for c in b: h[c] += 1
    return h
def l1(a, b, la, lb):
    return sum(abs(x * lb - y * la) for x, y in zip(a, b)) * 1000 // (la * lb)
for p in sys.argv[1:]:
    d = open(p, 'rb').read(); n = len(d); half = n // 2; L = n // (64 * K)
    def chunks(base):
        return [hist(d[base + (2 * c + 1) * half // (2 * K) - L // 2: base + (2 * c + 1) * half // (2 * K) - L // 2 + L]) for c in range(K)]
    A, B = chunks(0), chunks(half)
    m = [min(l1(a, b, L, L) for a in A) for b in B]
    print('%-30s %10d  minima %s  max %d median %d' % (p.split('/')[-1][:30], n, m, max(m), sorted(m)[K // 2]))
