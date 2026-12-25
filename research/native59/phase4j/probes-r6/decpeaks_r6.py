#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R6): new file. Summary of probes-d1/peaks.sh's lines (decoder peaks, max of 3 alternated
# decodes, MiB): per policy and thread count the largest ru_maxrss / footprint over the files for p4j-rf and p4j-r6, the
# largest per-file rise of each, and how many files rise by more than 0.25 MiB.
import sys, re, collections
R = collections.defaultdict(list)
for l in open(sys.argv[1]):
    m = re.match(r"d (\S+)\s+pol=(\d+) T=(\d+)\s+\S+ rss ([\d.]+) fp ([\d.]+)\s+\S+ rss ([\d.]+) fp ([\d.]+)", l)
    if m: R[(int(m.group(3)), int(m.group(2)))].append([m.group(1)] + [float(x) for x in m.groups()[3:]])
print("| policy | T | files | max rss rf -> r6 | max fp rf -> r6 | largest rise rss / fp | files rising > 0.25 MiB (rss / fp) |")
print("|---|---|---:|---|---|---|---|")
for (t, p) in sorted(R):
    a = R[(t, p)]
    print("| %d | %d | %d | %.1f -> %.1f | %.1f -> %.1f | %+.2f / %+.2f | %d / %d |" % (p, t, len(a),
        max(x[1] for x in a), max(x[3] for x in a), max(x[2] for x in a), max(x[4] for x in a),
        max(x[3] - x[1] for x in a), max(x[4] - x[2] for x in a),
        sum(1 for x in a if x[3] - x[1] > .25), sum(1 for x in a if x[4] - x[2] > .25)))
