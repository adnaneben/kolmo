#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code. probes-r7c/pksum.py with the MIN over runs per cell (file,
# policy, binary) as well as the max. Why: in the round-8 peaks single runs of every binary, the base b0 included, read
# about +512-560 KiB above the other runs of the same cell (e.g. webster p8 p4j-r8-s4 135552 / 135024 / 135024 KiB,
# exe__ooffice-x86 p12 p4j-r8-b0 25776 / 25248 / 25776), a system effect that the max over runs turns into false
# rises or falls; the min over runs is the statistic lane R7C used ("min of two alternated runs"). Prints, per binary
# against REF, both statistics: the cell range, cells 16 KiB or more above REF, the per-policy preset maxima, and every
# cell that rises (decision 8: every per-file rise is reported).
#   pkmin.py PEAKS.tsv REF_BIN_NAME
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])]
ref = sys.argv[2]
cell = collections.defaultdict(list)
for f, p, side, t, b, k, rss, fp in rows:
    cell[(f, p, b.split("/")[-1])].append(int(rss))
bins = sorted({k[2] for k in cell}); keys = sorted({(k[0], k[1]) for k in cell})
pols = sorted({k[1] for k in keys}, key=int)
for stat, fn in (("min over runs", min), ("max over runs", max)):
    print("== %s" % stat)
    for b in bins:
        if b == ref: continue
        d = [((fn(cell[(f, p, b)]) - fn(cell[(f, p, ref)])) // 1024, f, p) for f, p in keys if (f, p, b) in cell and (f, p, ref) in cell]
        up = [x for x in d if x[0] >= 16]
        print("%s vs %s: cells %d, rss change KiB min %d max %d, cells >= +16 KiB: %d, cells <= -16 KiB: %d" % (
            b, ref, len(d), min(x[0] for x in d), max(x[0] for x in d), len(up), len([x for x in d if x[0] <= -16])))
        pm = []
        for p in pols:
            a = max(fn(cell[(f, p, b)]) for f, q in keys if q == p and (f, p, b) in cell)
            r = max(fn(cell[(f, p, ref)]) for f, q in keys if q == p and (f, p, ref) in cell)
            pm.append("p%s %+d" % (p, (a - r) // 1024))
        print("   preset maxima (KiB): " + ", ".join(pm))
        if stat == "min over runs":
            hist = collections.Counter(x[0] for x in d)
            print("   per-cell histogram (KiB: cells): " + ", ".join("%+d: %d" % (k, hist[k]) for k in sorted(hist)))
            byf = collections.defaultdict(list)
            for x in up: byf[x[1]].append("p%s %+d" % (x[2], x[0]))
            for f in sorted(byf): print("   rise %-40s %s" % (f[:40], " ".join(byf[f])))
