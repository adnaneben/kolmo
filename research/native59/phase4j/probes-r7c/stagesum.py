#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Attribution of peak changes along a chain of binaries
# (peaks.py rows; the binaries in the given order, e.g. p4j-r6fix p4j-r7-s1 (+GT) p4j-r7-s2 (+DW) p4j-r7-s3 (+DR)
# p4j-r7 (+EN) p4j-r7c): per cell (file, policy) the MIN over runs of ru_maxrss (the text pages a run touches are the
# same in every run; the min drops runs that touched more data), then for every step of the chain: cells up by 16 KiB
# or more, cells down, the sum of the changes, and the preset maxima (max over files per policy, of the per-cell min).
#   stagesum.py PEAKS.tsv BIN...
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])]
chain = sys.argv[2:]
mn = {}
for f, p, side, t, b, k, rss, fp in rows:
    key = (f, int(p), b)
    mn[key] = min(mn.get(key, 1 << 62), int(rss))
cells = sorted({(k[0], k[1]) for k in mn})
pols = sorted({c[1] for c in cells})
print("cells", len(cells), "steps of the chain (ru_maxrss, min over runs, KiB):")
for a, b in zip(chain, chain[1:]):
    d = [(mn[(f, p, b)] - mn[(f, p, a)]) // 1024 for f, p in cells]
    up = sum(1 for x in d if x >= 16); dn = sum(1 for x in d if x <= -16)
    hist = collections.Counter(x for x in d if x)
    print("  %-11s -> %-11s up>=16: %3d  down<=-16: %3d  sum %+6d KiB  changes %s" % (a, b, up, dn, sum(d), dict(sorted(hist.items()))))
first, last = chain[0], chain[-1]
d = [((mn[(f, p, last)] - mn[(f, p, first)]) // 1024, f, p) for f, p in cells]
files_up = sorted({f for x, f, p in d if x >= 16})
print("  %s -> %s: cells up >= 16 KiB %d, on %d files; range %+d .. %+d KiB" % (first, last, sum(1 for x in d if x[0] >= 16),
      len(files_up), min(x[0] for x in d), max(x[0] for x in d)))
print("preset maxima (max over files of the per-cell min, KiB):")
for p in pols:
    print("  p%d " % p + "  ".join("%s %d" % (b, max(mn[(f, q, b)] for f, q in cells if q == p) // 1024) for b in chain))
