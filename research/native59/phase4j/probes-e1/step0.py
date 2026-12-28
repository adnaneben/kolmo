#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. The step-0 table of lanes/E1.md from the runs of
# `tl.sh run` (DIR/<file>.p<policy>.t4.r<k>.{c,d}.tsv): per file, the run with the smallest encode wall, its stages
# (tl.py -sum columns, ms) and the decode's phases (decode_col, decode_inv, final CRC). Markdown on stdout.
#   step0.py DIR POLICY
import os, sys, subprocess, collections
d, pol = sys.argv[1], sys.argv[2]
here = os.path.dirname(os.path.abspath(__file__))
runs = collections.defaultdict(list)
tag = ".p%s.t4." % pol
for f in sorted(os.listdir(d)):
    if f.endswith(".c.tsv") and tag in f:
        runs[f.split(tag)[0]].append(f)


def tl(args):
    return subprocess.run([sys.executable, "-I", here + "/tl.py"] + args, capture_output=True, text=True).stdout


cols = "wall trial join prerun sortT sort1T_L0 sort1T_L1+ seqwin model K crc other".split()
print("| file | " + " | ".join(cols) + " | dec wall | dcol | dinv | dcrc |")
print("|" + "---|" * (len(cols) + 5))
tot = collections.defaultdict(float)
for name, fs in sorted(runs.items()):
    rows = []
    for f in fs:
        out = tl(["-sum", os.path.join(d, f)]).split("\n")
        r = dict(zip(out[0].split("\t"), out[1].split("\t")))
        r["_f"] = f
        rows.append(r)
    r = min(rows, key=lambda x: float(x["wall"]))
    dv = {"wall": 0.0, "dcol": 0.0, "dinv": 0.0, "dcrc": 0.0}
    for line in tl([os.path.join(d, r["_f"].replace(".c.tsv", ".d.tsv"))]).split("\n"):
        p = line.replace(" ms;", "").split()
        if line.startswith("wall"):
            dv["wall"] = float(p[1])
        elif len(p) == 2 and p[0] in dv:
            dv[p[0]] = float(p[1])
    for c in cols:
        if c != "K":
            tot[c] += float(r[c])
    for k in dv:
        tot["d." + k] += dv[k]
    print("| %s | %s | %.1f | %.1f | %.1f | %.1f |" % (name, " | ".join(r[c] for c in cols), dv["wall"], dv["dcol"],
                                                       dv["dinv"], dv["dcrc"]))
print("| **sum** | %s | %.1f | %.1f | %.1f | %.1f |" % (" | ".join("%.1f" % tot[c] if c != "K" else "" for c in cols),
                                                        tot["d.wall"], tot["d.dcol"], tot["d.dinv"], tot["d.dcrc"]))
