#!/usr/bin/env python3
"""Totals of sizes.sh rows: per split, per tool, over the files every tool has a row for; and per file the change of
the columnar build against main at each level. usage: summary.py main.tsv col.tsv [more.tsv...]"""
import sys, collections
rows = collections.defaultdict(dict)   # (split, file) -> tool -> size
orig = {}
for p in sys.argv[1:]:
    for line in open(p):
        sp, f, n, tool, z = line.rstrip('\n').split('\t')
        rows[(sp, f)][tool] = int(z); orig[(sp, f)] = int(n)
tools = sorted({t for r in rows.values() for t in r})
for sp in ['dev', 'holdout']:
    keys = [k for k in rows if k[0] == sp and all(t in rows[k] for t in tools)]
    if not keys: continue
    print(f'## {sp}: {len(keys)} files, {sum(orig[k] for k in keys):,} bytes')
    for t in tools:
        print(f'  {t:10s} {sum(rows[k][t] for k in keys):>14,}')
print('\n## per file: col / main - 1 at each level')
lv = sorted({t.split('-', 1)[1] for t in tools if t.startswith('col-')})
for k in sorted(rows):
    r = rows[k]
    cells = [f"{lv_}:{(r['col-' + lv_] / r['main-' + lv_] - 1) * 100:+6.1f}%" for lv_ in lv if 'col-' + lv_ in r and 'main-' + lv_ in r]
    best = min((r[t], t) for t in r if not t.startswith('col'))
    print(f'{k[0]:7s} {k[1]:40s} ' + ' '.join(cells) + f'   best other: {best[1]} {best[0]:,}')
