#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code. The 30-file peak table of lanes/M1.md from cmpq.py's output
# (two builds, BASE / NEW): per policy and thread count, the max over the files of each build's encoder ru_maxrss (max
# of the runs), the file that sets it, and every file whose NEW peak exceeds BASE by more than 0.5 MiB.
#   python3 cmpq.py ROWS.tsv BASE NEW > CMP.txt; python3 peaks30.py CMP.txt
import sys, collections
P = {7: "runs", 8: "lite", 9: "mix", 10: "fast", 11: "strong", 12: "auto"}
rows = collections.defaultdict(list)
for l in open(sys.argv[1]):
    if "|" not in l or l.startswith("file"): continue
    head, rss = l.split("|")[0].split(), l.split("|")[1].split("/")
    name, pol, t = " ".join(head[:-3]), int(head[-3]), int(head[-2])
    rows[(pol, t)].append((name, float(rss[0]), float(rss[1])))
print("| preset | T | base max (file) | new max (file) | new above base by > 0.5 MiB |")
print("|---|---|---|---|---|")
for (pol, t) in sorted(rows):
    r = rows[(pol, t)]
    b = max(r, key=lambda x: x[1]); n = max(r, key=lambda x: x[2])
    up = ["%s %.1f -> %.1f" % (x[0], x[1], x[2]) for x in r if x[2] > x[1] + 0.5]
    print("| %s | %d | %.1f (%s) | %.1f (%s) | %s |" % (P[pol], t, b[1], b[0], n[2], n[0], "; ".join(up) or "none"))
