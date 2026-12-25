#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only (tuning set). Grid over the guard's thresholds on the C probe's
# output (evalc.py OUT): rule 1 T; rule 3 on mean(b0, b1) >= A3 (or min with MIN=1), b8 <= B3, late >= C3; rule 2 fixed
# (all >= 0.9). Counts false splits (FS, a keep label: the bar missed) and false keeps (FK, a split label: p4j-sf's
# frame where the split was better), "both" labels never wrong; ranks by FS + FK. Inputs where lane L cuts (the guard
# is not asked) take lane L's answer.
#   python3 -I gridc.py ORACLE.tsv OUT.tsv
import sys, os, itertools
lab = {}
for l in open(sys.argv[1]):
    c = l.rstrip("\n").split("\t")
    if c[0] != "name": lab[c[0]] = c[2]
rows = []
for l in open(sys.argv[2]):
    nm, v = l.rstrip("\n").split("\t"); v = v.split()
    if nm in lab and len(v) >= 12 and lab[nm] != "both":
        rows.append((nm, lab[nm], int(v[2]), float(v[5]), float(v[6]), float(v[7]), float(v[8]), float(v[9]), float(v[10])))
MIN = os.environ.get("MIN")
def errs(T, A3, B3, C3):
    fs, fk = [], []
    for nm, L, lanel, e, al, b0, b1, b8, late in rows:
        if lanel == 2: keep = False
        else:
            m = min(b0, b1) if MIN else (b0 + b1) / 2
            keep = e >= T or al >= 0.9 or (m >= A3 and b8 <= B3 and late >= C3)
        if L == "keep" and not keep: fs.append(nm)
        if L == "split" and keep: fk.append(nm)
    return fs, fk
res = []
for T, A3, B3, C3 in itertools.product([x / 1000 for x in range(40, 62, 2)], (0.01, 0.015, 0.02, 0.025, 0.03),
                                       (0.025, 0.03, 0.035, 0.04), (0.35, 0.4, 0.45, 0.5)):
    fs, fk = errs(T, A3, B3, C3)
    res.append((len(fs) + len(fk), len(fs), T, A3, B3, C3, fs, fk))
res.sort(key=lambda r: (r[0], r[1], -r[2]))
for r in res[:15]:
    print("err %d FS %d T %.3f A3 %.3f B3 %.3f C3 %.2f FK=%s" % (r[0], r[1], r[2], r[3], r[4], r[5], r[7]))
print("FS of best:", res[0][6])
