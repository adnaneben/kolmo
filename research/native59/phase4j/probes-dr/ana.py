#!/usr/bin/env python3
# CLAUDE 2026-12-25 (lane DR): summary of dab.py rows with a chosen statistic per file (min or median over rounds),
# totals per arm and preset against the first arm, and per-file changes for the files named with -f.
#   ana.py STAT(min|med) ROWS.tsv [ROWS2.tsv ...] [-f FILE ...]
import sys, statistics, collections
stat = sys.argv[1]
args = sys.argv[2:]
files_sel = []
if '-f' in args:
    k = args.index('-f'); files_sel = args[k + 1:]; args = args[:k]
res = collections.defaultdict(list); n = {}; arms = []; loads = []
for p in args:
    for l in open(p):
        r, arm, pol, f, size, cyc, ins, load = l.rstrip('\n').split('\t')
        if arm not in arms: arms.append(arm)
        res[(arm, pol, f)].append((int(cyc), int(ins))); n[f] = int(size); loads.append(float(load))
fn = min if stat == 'min' else statistics.median
pols = sorted(set(k[1] for k in res), key=int)
print('load1 during the rows: min %.1f median %.1f max %.1f' % (min(loads), statistics.median(loads), max(loads)))
for pol in pols:
    files = sorted(set(k[2] for k in res if k[1] == pol))
    tb = sum(n[f] for f in files)
    base = None
    for arm in arms:
        if not all((arm, pol, f) in res for f in files): continue
        c = sum(fn([x[0] for x in res[(arm, pol, f)]]) for f in files)
        i = sum(statistics.median([x[1] for x in res[(arm, pol, f)]]) for f in files)
        if base is None: base = (c, i)
        print('policy %s %-10s %8.2f c/B %7.1f i/B  cyc %+6.2f%%  instr %+.3f%%' % (pol, arm, c / tb, i / tb, 100 * (c / base[0] - 1), 100 * (i / base[1] - 1)))
    for f in files_sel:
        ff = [x for x in files if x.startswith(f)]
        for x in ff:
            v = [fn([y[0] for y in res[(arm, pol, x)]]) for arm in arms if (arm, pol, x) in res]
            print('   %-30s %8.1f Mc ' % (x[:30], v[0] / 1e6) + ' '.join('%+6.2f%%' % (100 * (w / v[0] - 1)) for w in v[1:]))
