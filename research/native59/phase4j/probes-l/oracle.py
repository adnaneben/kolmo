#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
"""lane L: per-file preset oracle (Lagrangian sweep) against fast's totals, from bench rows.
usage: oracle.py ROWS.tsv PREFIX PANEL.tsv...   (PREFIX e.g. p4j-r2)"""
import sys
rows, pre = sys.argv[1], sys.argv[2]
files = []
for pf in sys.argv[3:]:
    for line in open(pf):
        f = line.rstrip('\n').split('\t')
        if len(f) >= 4 and f[2].isdigit(): files.append(f[3])
D = {}
for l in open(rows):
    f = l.rstrip('\n').split('\t')
    if f[0] != 'family': D[(f[2], f[3])] = (int(f[5]), int(f[8]), int(f[13]))
K = ['lite', 'mix', 'fast', 'strong']
F = [sum(D[(p, pre + '-fast')][i] for p in files) for i in range(3)]
res = []
for wl in [x / 1e6 for x in range(1, 600)]:
    for we in (0.0, 0.25, 0.5, 0.75, 1.0):
        pick = {p: min(K, key=lambda k: D[(p, pre + '-' + k)][0] + wl * (we * D[(p, pre + '-' + k)][1] + (1 - we) * D[(p, pre + '-' + k)][2])) for p in files}
        t = [sum(D[(p, pre + '-' + pick[p])][i] for p in files) for i in range(3)]
        if t[0] <= F[0]:
            res.append((max(t[1] / F[1], t[2] / F[2]), t, wl, we, pick))
res.sort(key=lambda x: x[0])
for r in res[:3]:
    t = r[1]
    print('lambda %.1e we %.2f bytes %+d enc %+.2f%% dec %+.2f%%' % (r[2], r[3], t[0] - F[0], 100 * (t[1] / F[1] - 1), 100 * (t[2] / F[2] - 1)))
best = res[0][4]
for p in files:
    if best[p] != 'fast': print('  %-40s %s' % (p.split('/')[-1][:40], best[p]))
