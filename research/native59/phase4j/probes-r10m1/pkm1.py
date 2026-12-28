#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code. Lane M1's peak tables from probes-r7c/peaks.py rows
# (quiet_m1.sh peaks): per side (1T/4T decoder/encoder) and per pair (A vs REF), with the MIN over the 3 runs per cell
# (file, policy, binary) as probes-r8/pkmin.py: the cell range, the per-cell histogram, the preset maxima (max over the
# 30 files per policy) and every per-file rise of 16 KiB or more. Pairs: p4j-r10m1 vs p4j-r10m1-b0 (same session, same
# link name), p4j-r10m1 vs p4j-r10, p4j-r10m1 vs p4j-r9, and the controls p4j-r10 vs p4j-r10m1-b0 (the base's two
# builds) and p4j-r10m1-b0 vs p4j-r9 (round 10's own rise in this session).
#   python3 -I pkm1.py LOGDIR      (reads LOGDIR/peaks-m1-T{1,4}-{d,c}.tsv)
#   python3 -I pkm1.py LOGDIR r9held (quiet_m1.sh peaks9: reads LOGDIR/peaks9-m1-T1-{d,c}.tsv, where all three binaries
#                                     are linked as p4j-r10m1: p4j-r10m1-r9 = claude/p4j-r9 895f715b, the round's base)
import sys, collections
D = sys.argv[1]
R9 = len(sys.argv) > 2 and sys.argv[2] == "r9held"
LAB = (("T1-d", "1T decoder"), ("T1-c", "1T encoder"), ("T4-d", "4T decoder"), ("T4-c", "4T encoder"))
PAIRS = (("p4j-r10m1", "p4j-r10m1-b0"), ("p4j-r10m1", "p4j-r10"), ("p4j-r10m1", "p4j-r9"),
         ("p4j-r10", "p4j-r10m1-b0"), ("p4j-r10m1-b0", "p4j-r9"))
ABS = ("p4j-r9", "p4j-r10m1-b0", "p4j-r10", "p4j-r10m1")
PFX = "peaks-m1"
if R9:
    LAB = LAB[:2]; PFX = "peaks9-m1"
    PAIRS = (("p4j-r10m1", "p4j-r10m1-r9"), ("p4j-r10m1-b0", "p4j-r10m1-r9"), ("p4j-r10m1", "p4j-r10m1-b0"))
    ABS = ("p4j-r10m1-r9", "p4j-r10m1-b0", "p4j-r10m1")
for k, lab in LAB:
    cell = collections.defaultdict(list)
    for l in open("%s/%s-%s.tsv" % (D, PFX, k)):
        f, p, side, t, b, run, rss, fp = l.rstrip("\n").split("\t")
        cell[(f, int(p), b)].append(int(rss))
    keys = sorted({(f, p) for f, p, b in cell}); pols = sorted({p for f, p in keys})
    print("## %s (ru_maxrss, KiB, min of %d runs per cell)\n" % (lab, len(next(iter(cell.values())))))
    print("| pair | cells | change min..max | histogram (KiB: cells) | preset maxima p7..p12 |")
    print("|---|---:|---|---|---|")
    rises = {}
    for a, r in PAIRS:
        d = [((min(cell[(f, p, a)]) - min(cell[(f, p, r)])) // 1024, f, p) for f, p in keys]
        h = collections.Counter(x[0] for x in d)
        pm = []
        for p in pols:
            A = max(min(cell[(f, p, a)]) for f, q in keys if q == p); R = max(min(cell[(f, p, r)]) for f, q in keys if q == p)
            pm.append("%+d" % ((A - R) // 1024))
        print("| %s vs %s | %d | %+d..%+d | %s | %s |" % (a, r, len(d), min(x[0] for x in d), max(x[0] for x in d),
              ", ".join("%+d: %d" % (v, h[v]) for v in sorted(h)), " ".join(pm)))
        byf = collections.defaultdict(list)
        for x in d:
            if x[0] >= 16: byf[x[1]].append("p%d %+d" % (x[2], x[0]))
        rises[(a, r)] = byf
    print()
    for (a, r), byf in rises.items():
        if a != "p4j-r10m1": continue
        print("- every cell of %s at +16 KiB or more against %s: %s" % (a, r, "; ".join("%s: %s" % (f, " ".join(v)) for f, v in sorted(byf.items())) or "none"))
    print("- absolute preset maxima (MiB, max over files of the min over runs): " + "; ".join(
        "%s %s" % (b, " ".join("%.2f" % (max(min(cell[(f, p, b)]) for f, q in keys if q == p) / 2**20) for p in pols))
        for b in ABS))
    print()
