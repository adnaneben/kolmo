#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Per-stage comparison of two timeline builds (tl.sh run
# outputs DIR<arm>-<rep>/<file>.p<policy>.t4.r1.c.tsv): for each file the MINIMUM over the reps of the wall, the
# P5 join, the pre-run, the sort's one-thread part at the byte level and at the integer levels, and the whole sort,
# for arm A and arm B, and the sums. Minimums are less sensitive to other processes than medians (each stage's
# shortest run is the one least disturbed). Development hints only.
#   stagecmp.py DIR ARM_A ARM_B REPS POLICY
import os, sys, subprocess, collections
d, A, B, reps, pol = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4]), sys.argv[5]
here = os.path.dirname(os.path.abspath(__file__))
cols = ["wall", "join", "prerun", "sort1T_L0", "sort1T_L1+", "sortT", "model"]
val = collections.defaultdict(lambda: collections.defaultdict(list))
for arm in (A, B):
    for r in range(1, reps + 1):
        dd = d + "%s-%d" % (arm, r)  # DIR is a prefix: DIR<arm>-<rep>
        fs = sorted(os.path.join(dd, f) for f in os.listdir(dd) if f.endswith(".p%s.t4.r1.c.tsv" % pol))
        out = subprocess.run([sys.executable, "-I", here + "/tl.py", "-sum"] + fs, capture_output=True, text=True).stdout
        lines = out.strip().split("\n")
        h = lines[0].split("\t")
        for l in lines[1:]:
            v = dict(zip(h, l.split("\t")))
            name = v["file"].split(".p%s.t4" % pol)[0]
            for c in cols: val[(arm, name)][c].append(float(v[c]))
names = sorted({n for _, n in val})
print("min over %d reps, ms: %s -> %s" % (reps, A, B))
print("%-34s " % "file" + " ".join("%17s" % c for c in cols))
tot = collections.defaultdict(float)
for n in names:
    row = []
    for c in cols:
        a, b = min(val[(A, n)][c]), min(val[(B, n)][c])
        tot[(A, c)] += a; tot[(B, c)] += b
        row.append("%7.1f -> %7.1f" % (a, b))
    print("%-34s " % n[:34] + " ".join(row))
print("%-34s " % "SUM" + " ".join("%7.1f -> %7.1f" % (tot[(A, c)], tot[(B, c)]) for c in cols))
