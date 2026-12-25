#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only (tuning set only). For candidate cost weights w(H0) and match
# cost scales a of the bytes-at-stake estimate (featana2.py), the best threshold and its errors on the tuning inputs
# whose label depends on bytes (split, or keep with a bytes miss).
#   python3 -I wsearch.py ORACLE.tsv FEATDIR
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
exec(open(os.path.join(HERE, "featana2.py")).read().split("rows = []")[0])
data = {nm: load(nm) for nm in lab}

def est2(pr, wf, a):
    one = split = 0.0
    for side, b, h0, own, fst in pr:
        c = wf(h0)
        for o, fs in zip(own, fst):
            if side == 0: v = c * f_of(o, a); one += v; split += v
            else: one += c * f_of(max(o, fs), a); split += c * f_of(o, a)
    return (split - one) / max(one, 1e-9)

W0 = {"h0": lambda h: h, "exp5": lambda h: 2 ** (h - 5), "exp4": lambda h: 2 ** (h - 4), "lin3": lambda h: max(h - 3, 0.25),
     "one": lambda h: 1.0, "exp6": lambda h: 2 ** (h - 6), "pow2": lambda h: h * h, "pow3": lambda h: h ** 3}
W = {k: v for k, v in W0.items() if k in os.environ.get("WS", " ".join(W0)).split()}
for wn, wf in W.items():
    for a in tuple(float(v) for v in os.environ.get("AS", "16 24 48").split()):
        res = []
        for nm, pr in data.items():
            Lb = lab[nm]
            if Lb[0] == "both": continue
            bk = Lb[0] == "keep" and "bytes" in Lb[4]
            if Lb[0] == "keep" and not bk: continue
            res.append((est2(pr, wf, a), Lb[0], nm, Lb[1]))
        res.sort()
        best = None
        for i in range(len(res) + 1):
            T = res[i][0] if i < len(res) else 9
            fs = sum(1 for r in res if r[0] < T and r[1] == "keep"); fk = sum(1 for r in res if r[0] >= T and r[1] == "split")
            if best is None or fs + fk < best[0]: best = (fs + fk, fs, fk, T)
        T = best[3]
        print(wn, a, "errors", best[:3], "T=%.4f" % T)
        print("   FS:", [(r[2], "%.3f" % r[0], r[3]) for r in res if r[0] < T and r[1] == "keep"])
        print("   FK:", [(r[2], "%.3f" % r[0], r[3]) for r in res if r[0] >= T and r[1] == "split"])
