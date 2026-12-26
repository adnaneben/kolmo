#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# fit.py: split the encoder's instructions and cycles per head level, per run, per later length step and per
#         mantissa bit by least squares over the 33 block-sorted strings (lane Q's and DR's method, for the encoder).
#
# WHAT: reads COUNTS (elcount's decisions per string, as counts.tsv: name n runs heads len_later mantissa header)
#       and one or more elcyc outputs (per-string rows: name n z enc_c/B enc_i/B ...), and fits
#           total = a*heads + b*runs + c*e + d*n + f   (e = later length steps = mantissa bits: the two counts are
#       equal, one exponent step and one mantissa bit per unit of e, so they share one coefficient; f = per call)
#       for instructions and for cycles (plain normal equations, no weights). Prints the coefficients and the share
#       of the total each term explains. Development tool. Pure Python (no numpy on this host).
# WHO:  Claude, 2026-12-26, lane EL (round 8). New file.
#
# Usage: fit.py COUNTS ELCYC_OUT...
import sys

def solve(A, y):
    k = len(A[0])
    M = [[sum(r[i] * r[j] for r in A) for j in range(k)] + [sum(r[i] * v for r, v in zip(A, y))] for i in range(k)]
    for c in range(k):
        p = max(range(c, k), key=lambda r: abs(M[r][c]))
        M[c], M[p] = M[p], M[c]
        for r in range(k):
            if r != c:
                f = M[r][c] / M[c][c]
                M[r] = [a - f * b for a, b in zip(M[r], M[c])]
    return [M[i][k] / M[i][i] for i in range(k)]

def main():
    cnt = {}
    for line in open(sys.argv[1]):
        c = line.split()
        if c[0] == 'name':
            continue
        cnt[c[0]] = [int(v) for v in c[1:]]
    names = ['heads', 'runs', 'e(step+bit)', 'bytes', 'call']
    for path in sys.argv[2:]:
        A, yi, yc = [], [], []
        for line in open(path):
            c = line.rstrip('\n').split('\t')
            if c[0] == 'TOTAL' or c[0] not in cnt:
                continue
            n, runs, heads, le, m, _hdr = cnt[c[0]]
            assert int(c[1]) == n, (c[0], c[1], n)
            # le and m differ only on tiny strings (e.g. the 360-byte mp3 block: 51 against 59)
            A.append([heads, runs, le, n, 1])
            yi.append(float(c[4]) * n)
            yc.append(float(c[3]) * n)
        tot = [sum(r[j] for r in A) for j in range(5)]
        print(path)
        for lab, y in (('instructions', yi), ('cycles', yc)):
            x = solve(A, y)
            Y = sum(y)
            print('  %-12s ' % lab + '  '.join('%s %.1f (%.1f%%)' % (nm, v, 100 * v * t / Y) for nm, v, t in zip(names, x, tot)))
            res = [v - sum(a * b for a, b in zip(r, x)) for r, v in zip(A, y)]
            print('  %-12s max |residual| %.2f%% of a string' % ('', 100 * max(abs(e) / v for e, v in zip(res, y))))

main()
