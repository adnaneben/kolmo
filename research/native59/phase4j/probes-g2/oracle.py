#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, test only. The ORACLE of lite's split decision on a set of 32-64 MiB inputs:
# for each input, does lane T's split frame (p4j-r5's) meet lane G2's bar against p4j-sf's frame (ROUND6.md section 8)?
#   bytes <= 1.04x, encode and decode instructions <= 1.10x, encoder and decoder max RSS not above p4j-sf's
#   (TOL = 1 MiB of tolerance, as lanes RF and RF-verify used: single /usr/bin/time runs on a shared machine)
# at one AND at four threads. Label "split" (the cut meets the bar: the guard must cut, ROUND6's exception "where
# p4j-r5's split frame is better, keep it" included, since the split is also the smaller encoder), "keep" (the cut
# misses: the guard must keep one block) or "both" (p4j-sf's frame is already the split: lane L's rule cuts).
# Sources (rows of sf and r5 metrics): lane RF's rfdiff.tsv (columns of probes-rf/rfdiff.py), RF-verify's
# lite-*.tsv (columns of verify-rf/vdiff.py), and lane G2's own runs (g2run.py, the vdiff.py layout). When an input
# appears in several sources, every row must pass.
#   python3 -I oracle.py OUT.tsv SRC...     SRC: rf:FILE | vrf:FILE | g2:FILE
import sys
TOL = 1 << 20
OUT, SRCS = sys.argv[1], sys.argv[2:]
rows = {}   # name -> list of (T, sf(bytes, enc, dec, encpk, decpk), r5(...), frames_equal)

def add(name, n, t, sf, r5, eq):
    rows.setdefault(name, {"n": n, "r": []})["r"].append((t, sf, r5, eq))

for s in SRCS:
    kind, f = s.split(":", 1)
    for line in open(f):
        c = line.rstrip("\n").split("\t")
        if kind == "rf":
            if len(c) < 25 or c[2] != "8": continue
            m = [int(v) for v in c[13:25]]
            sf = (int(c[6]), m[0], m[1], m[2], m[3]); r5 = (int(c[7]), m[4], m[5], m[6], m[7])
            add(c[0], int(c[1]), int(c[3]), sf, r5, c[12] == "both")
        else:   # vrf / g2: name n T frame ok thr old, then per arm: size enc dec encfp decfp encrss decrss
            if len(c) < 21: continue
            a = [int(v) for v in c[7:21]]
            sf = (a[0], a[1], a[2], a[5], a[6]); r5 = (a[7], a[8], a[9], a[12], a[13])
            add(c[0], int(c[1]), int(c[2]), sf, r5, c[3] == "sf=r5=rf")

with open(OUT, "w") as out:
    out.write("name\tn\tlabel\tbytes_r5/sf\tenc\tdec\tencpk_MiB\tdecpk_MiB\tmisses\n")
    for name in sorted(rows):
        e = rows[name]; why = set(); worst = [0.0, 0.0, 0.0, -1e9, -1e9]; both = all(r[3] for r in e["r"])
        for t, sf, r5, eq in e["r"]:
            if eq: continue
            br, er, dr = r5[0] / sf[0] - 1, r5[1] / sf[1] - 1, r5[2] / sf[2] - 1
            ep, dp = (r5[3] - sf[3]) / (1 << 20), (r5[4] - sf[4]) / (1 << 20)
            worst = [max(worst[0], br), max(worst[1], er), max(worst[2], dr), max(worst[3], ep), max(worst[4], dp)]
            if r5[0] * 100 > sf[0] * 104: why.add("bytes")
            if r5[1] * 10 > sf[1] * 11: why.add("enc%dT" % t)
            if r5[2] * 10 > sf[2] * 11: why.add("dec%dT" % t)
            if r5[3] > sf[3] + TOL: why.add("encpk%dT" % t)
            if r5[4] > sf[4] + TOL: why.add("decpk%dT" % t)
        label = "both" if both else ("keep" if why else "split")
        out.write("%s\t%d\t%s\t%+.2f%%\t%+.1f%%\t%+.1f%%\t%+.1f\t%+.1f\t%s\n" % (
            name, e["n"], label, 100 * worst[0], 100 * worst[1], 100 * worst[2], worst[3], worst[4],
            ",".join(sorted(why)) or "-"))
