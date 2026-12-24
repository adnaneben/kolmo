#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only (tuning set). Grid over the bytes-at-stake estimate's three
# shape constants: weight 2^(g*H0), match cost f(len) = min(1, (a/len)^p). For each, the threshold that makes the
# fewest errors on the inputs whose label depends on bytes, and the margin of the panel's webster and akiyo below it.
#   python3 -I grid2.py ORACLE.tsv FEATDIR
import sys, os, itertools
HERE = os.path.dirname(os.path.abspath(__file__))
exec(open(os.path.join(HERE, "featana2.py")).read().split("rows = []")[0])
data = {}
for nm in lab:
    if lab[nm][0] == "both": continue
    if lab[nm][0] == "keep" and "bytes" not in lab[nm][4]: continue
    data[nm] = load(nm)

def est(pr, g, a, p):
    one = split = 0.0
    for side, b, h0, own, fst in pr:
        c = 2 ** (g * (h0 - 5))
        for o, fs in zip(own, fst):
            fo = 1.0 if o < 12 else min(1.0, (a / o) ** p)
            if side == 0: one += c * fo; split += c * fo
            else:
                m = max(o, fs); fm = 1.0 if m < 12 else min(1.0, (a / m) ** p)
                one += c * fm; split += c * fo
    return (split - one) / one

res = []
for g, a, p in itertools.product((0.5, 0.75, 1.0, 1.25, 1.5), (8.0, 12.0, 16.0, 24.0), (1.0, 1.5, 2.0)):
    v = sorted((est(pr, g, a, p), lab[nm][0], nm) for nm, pr in data.items())
    best = None
    for i in range(len(v) + 1):
        T = v[i][0] if i < len(v) else 9
        fs = sum(1 for r in v if r[0] < T and r[1] == "keep"); fk = sum(1 for r in v if r[0] >= T and r[1] == "split")
        if best is None or fs + fk < best[0]: best = (fs + fk, fs, fk, T)
    T = best[3]
    w = next(r[0] for r in v if r[2] == "panel:webster"); k = next(r[0] for r in v if r[2] == "panel:akiyo_cif.y4m")
    res.append((best[0], g, a, p, best[1], best[2], T, w / T, k / T,
                [r[2] for r in v if r[0] < T and r[1] == "keep"], [r[2] for r in v if r[0] >= T and r[1] == "split"]))
res.sort(key=lambda r: (r[0], r[7]))
for r in res[:25]:
    print("err %d g %.2f a %4.1f p %.1f FS %d FK %d T %.4f webster/T %.2f akiyo/T %.2f FK=%s" % (r[:9] + (r[10],)))
print("best FS:", res[0][9])
