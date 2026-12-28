#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only (tuning set). One line per input: label, bytes r5/sf, the
# bytes-at-stake estimate (weight 2^(H0-5), match scale A), own64 coverage per bin group, misses.
#   python3 -I table2.py ORACLE.tsv FEATDIR      A (12)
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
exec(open(os.path.join(HERE, "featana2.py")).read().split("rows = []")[0])
A = float(os.environ.get("A", "12"))
out = []
for nm in lab:
    pr = load(nm)
    one = split = 0.0; o64 = [0] * 16; cnt = [0] * 16
    for side, b, h0, own, fst in pr:
        c = 2 ** (h0 - 5)
        for o, fs in zip(own, fst):
            cnt[b] += 1; o64[b] += o >= 64
            if side == 0: v = c * f_of(o, A); one += v; split += v
            else: one += c * f_of(max(o, fs), A); split += c * f_of(o, A)
    cv = [o64[i] / cnt[i] for i in range(16)]
    out.append(((split - one) / one, nm, lab[nm], cv))
out.sort(key=lambda r: (r[2][0], r[0]))
for e, nm, L, cv in out:
    print("%-5s %-40s %8s est %6.2f%%  A %.2f B %.2f | b0 %.2f b1 %.2f b8 %.2f late %.2f | %s" % (
        L[0], nm[:40], L[1], 100 * e, sum(cv[:8]) / 8, sum(cv[8:]) / 8, cv[0], cv[1], cv[8], sum(cv[9:]) / 7, L[4][:50]))
