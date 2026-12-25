#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Summary of pw_e1.py rows: per codec the sum over the files of
# the median encode (and decode) walls, the change of each lane-E1 arm against its base arm, the A/A arm against the
# base fast arm (the noise floor), the files that rose by more than 2% (the keep rule), and the maximum peaks.
#   pwsum.py ROWS.tsv
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])]
h = rows[0]; rows = rows[1:]
ix = {c: i for i, c in enumerate(h)}
by = collections.defaultdict(dict)
for r in rows: by[r[ix["codec"]]][r[ix["file"]]] = r
files = sorted(set.intersection(*[set(v) for v in by.values()]))
def tot(c, col):
    return sum(float(by[c][f][ix[col]]) for f in files if by[c][f][ix[col]])
print("files: %d" % len(files))
for c in sorted(by):
    print("%-20s enc %8.3f s  dec %8.3f s  bytes %d  max rss %.1f MB" % (c, tot(c, "e_med"), tot(c, "d_med"),
          sum(int(by[c][f][ix["out"]]) for f in files), max(int(by[c][f][ix["e_rss"]]) for f in files) / 1e6))
def cmp(a, b, label):
    ta, tb = tot(a, "e_med"), tot(b, "e_med")
    print("%s: %s vs %s: encode %+.2f%% (%.3f -> %.3f s)" % (label, b, a, 100 * (tb / ta - 1), ta, tb))
    up = [(f.split("/")[-1], float(by[b][f][ix["e_med"]]) / float(by[a][f][ix["e_med"]]) - 1) for f in files
          if float(by[a][f][ix["e_med"]]) > 0.02]
    up = [u for u in up if u[1] > 0.02]
    if up: print("   files above +2%: " + ", ".join("%s %+.1f%%" % (n, 100 * d) for n, d in sorted(up, key=lambda x: -x[1])))
    same = all(by[a][f][ix["out"]] == by[b][f][ix["out"]] for f in files)
    print("   frame sizes equal: %s" % same)
for p in ("lite", "mix", "fast", "strong", "auto", "auto12"):
    for c in sorted(by):
        if c.endswith("-" + p) and c != "p4j-r6p0-" + p and c.startswith("p4j-") and "p4j-r6p0-" + p in by:
            cmp("p4j-r6p0-" + p, c, p)
if "p4j-r6p0-fast-aa" in by: cmp("p4j-r6p0-fast", "p4j-r6p0-fast-aa", "A/A")
