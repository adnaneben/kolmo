#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
"""lane L: evaluate given auto rules (a b c) on bench rows with the cached r (autofit-r.tsv).
usage: autoeval.py ROWS.tsv PREFIX 'a,b,c' ... (panel files = those in the cache)"""
import os, sys
here = os.path.dirname(os.path.abspath(__file__))
R = {}
for l in open(os.path.join(here, 'autofit-r.tsv')):
    p, r = l.split('\t'); R[p] = float(r)
rows, pre = sys.argv[1], sys.argv[2]
D = {}
for l in open(rows):
    f = l.rstrip('\n').split('\t')
    if f[0] != 'family': D[(f[2], f[3])] = (int(f[5]), int(f[8]), int(f[13]))
files = [p for (p, c) in D if c == pre + '-fast' and os.path.basename(p) in R]  # the cache holds base names
R = {p: R[os.path.basename(p)] for p in files}
F = [sum(D[(p, pre + '-fast')][i] for p in files) for i in range(3)]
for rule in sys.argv[3:]:
    a, b, c = map(float, rule.split(','))
    ch = lambda r: 'strong' if r < a else 'fast' if r < b else 'mix' if r < c else 'lite'
    t = [sum(D[(p, pre + '-' + ch(R[p]))][i] for p in files) for i in range(3)]
    print('rule %s: bytes %+d enc %+.2f%% dec %+.2f%% (%d files)' % (rule, t[0] - F[0], 100 * (t[1] / F[1] - 1), 100 * (t[2] / F[2] - 1), len(files)))
