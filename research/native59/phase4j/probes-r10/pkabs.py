#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): new file, not Codex code. Absolute preset maxima (MiB) of ru_maxrss in probes-r7c/peaks.py
# rows: per binary and policy, the maximum over the 30 files of the minimum (and of the maximum) over the runs.
#   python3 -I probes-r10/pkabs.py PEAKS.tsv...
import sys, collections
for fn in sys.argv[1:]:
    cell = collections.defaultdict(list)
    for l in open(fn):
        f, p, side, t, b, k, rss, fp = l.rstrip("\n").split("\t")
        cell[(b.split("/")[-1], p, f)].append(int(rss))
    bins = sorted({k[0] for k in cell}); pols = sorted({k[1] for k in cell}, key=int)
    print("== %s (MiB, max over files of min / max over runs)" % fn.rsplit("/", 1)[-1])
    for b in bins:
        print("  %-12s " % b + "  ".join("p%s %.2f/%.2f" % (p, max(min(v) for (bb, pp, f), v in cell.items() if bb == b and pp == p) / 2**20,
              max(max(v) for (bb, pp, f), v in cell.items() if bb == b and pp == p) / 2**20) for p in pols))
