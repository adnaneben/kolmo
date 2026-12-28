#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
"""lane L: auto refit. 1) run the profiler build at policy 12 on every panel file to get the column's runs per byte r
(first PJM column of the file); 2) read per-file bytes / encode / decode cycles of lite, mix, fast, strong from bench
rows; 3) evaluate threshold rules  r < a: strong; r < b: fast; r < c: mix; else lite  against fast's totals.
usage: autofit.py PROFBIN ROWS.tsv PANEL.tsv..."""
import os, re, subprocess, sys, itertools
prof, rows = sys.argv[1], sys.argv[2]
files = []
for pf in sys.argv[3:]:
    for line in open(pf):
        f = line.rstrip('\n').split('\t')
        if len(f) >= 4 and f[2].isdigit(): files.append(f[3])
cache = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'autofit-r.tsv')
R = {}
if os.path.exists(cache):
    for l in open(cache):
        p, r = l.split('\t'); R[os.path.basename(p)] = float(r)  # the cache holds base names
for p in files:
    if os.path.basename(p) in R: R[p] = R[os.path.basename(p)]; continue
    e = subprocess.run([prof, 'c', p, '/dev/null'], env=dict(os.environ, KW_POLICY='12'), capture_output=True, text=True).stderr
    m = re.search(r'PROFCOL m (\d+) runs (\d+)', e)
    R[p] = int(m.group(2)) / int(m.group(1)) if m else -1.0
    open(cache, 'a').write('%s\t%f\n' % (os.path.basename(p), R[p]))
D = {}
for l in open(rows):
    f = l.rstrip('\n').split('\t')
    if f[0] == 'family': continue
    D[(f[2], f[3])] = (int(f[5]), int(f[8]), int(f[13]))
pre = sys.argv[0] and None
P = {'lite': 'p4j-r2-lite', 'mix': 'p4j-r2-mix', 'fast': 'p4j-r2-fast', 'strong': 'p4j-r2-strong', 'auto': 'p4j-r2-auto'}
def tot(choice):
    b = e = d = 0
    for p in files:
        x = D[(p, P[choice(p)])]
        b += x[0]; e += x[1]; d += x[2]
    return b, e, d
F = tot(lambda p: 'fast')
A = tot(lambda p: 'auto')
print('fast  %d %d %d' % F)
print('auto  %d %+.2f%% %+.2f%% (r2 auto)' % (A[0] - F[0], 100 * (A[1] / F[1] - 1), 100 * (A[2] / F[2] - 1)))
for p in sorted(files, key=lambda p: R[p]):
    v = {k: D[(p, P[k])] for k in ('lite', 'mix', 'fast', 'strong')}
    print('%-30s r=%.3f ' % (os.path.basename(p)[:30], R[p]) + ' '.join('%s %d/%d/%d' % (k[0], v[k][0] - v['fast'][0], (v[k][1] - v['fast'][1]) // 1000000, (v[k][2] - v['fast'][2]) // 1000000) for k in ('lite', 'mix', 'strong')))
best = []
grid = [x / 100 for x in range(30, 101, 1)] + [9.9]
for a, b, c in itertools.combinations_with_replacement(grid, 3):
    def ch(p, a=a, b=b, c=c):
        r = R[p]
        return 'strong' if r < a else 'fast' if r < b else 'mix' if r < c else 'lite'
    t = tot(ch)
    if t[0] <= F[0]:
        best.append((max(t[1] / F[1], t[2] / F[2]), t[0] - F[0], a, b, c, t))
best.sort()
for x in best[:15]:
    print('a=%.2f b=%.2f c=%.2f  bytes %+d enc %+.2f%% dec %+.2f%%' % (x[2], x[3], x[4], x[1], 100 * (x[5][1] / F[1] - 1), 100 * (x[5][2] / F[2] - 1)))
print(len(best), 'rules meet the target')
