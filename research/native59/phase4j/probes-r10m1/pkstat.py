#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code. Location of the per-cell peak changes of lane M1's peak groups
# (the min over the runs per cell, as pkm1.py): per side and pair, the median and mean change in KiB and the share of
# cells below, at and above zero. At 4T the decoder's cells scatter by up to +-112 KiB even between two builds of the
# same code (p4j-r10 vs p4j-r10m1-b0), so the median says more than the preset maxima there.
#   python3 -I pkstat.py LOGDIR [r9held]
import sys, collections, statistics
D = sys.argv[1]
R9 = len(sys.argv) > 2 and sys.argv[2] == "r9held"
if R9:
    SIDES = ("T1-d", "T1-c"); PFX = "peaks9-m1"
    PAIRS = (("p4j-r10m1", "p4j-r10m1-r9"), ("p4j-r10m1-b0", "p4j-r10m1-r9"), ("p4j-r10m1", "p4j-r10m1-b0"))
else:
    SIDES = ("T1-d", "T1-c", "T4-d", "T4-c"); PFX = "peaks-m1"
    PAIRS = (("p4j-r10m1", "p4j-r10m1-b0"), ("p4j-r10m1", "p4j-r10"), ("p4j-r10", "p4j-r10m1-b0"),
             ("p4j-r10m1", "p4j-r9"), ("p4j-r10m1-b0", "p4j-r9"))
print("| side | pair | cells | median KiB | mean KiB | below / at / above 0 |")
print("|---|---|---:|---:|---:|---|")
for k in SIDES:
    cell = collections.defaultdict(list)
    for l in open("%s/%s-%s.tsv" % (D, PFX, k)):
        f, p, side, t, b, run, rss, fp = l.rstrip("\n").split("\t")
        cell[(f, int(p), b)].append(int(rss))
    keys = sorted({(f, p) for f, p, b in cell})
    for a, r in PAIRS:
        d = [(min(cell[(f, p, a)]) - min(cell[(f, p, r)])) / 1024 for f, p in keys]
        print("| %s | %s vs %s | %d | %+g | %+.1f | %d / %d / %d |" % (k, a, r, len(d), statistics.median(d),
              statistics.mean(d), sum(x < 0 for x in d), sum(x == 0 for x in d), sum(x > 0 for x in d)))
