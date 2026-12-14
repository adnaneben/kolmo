#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Validate the offline tables and report separate panels. No route fitting."""
from collections import Counter
import csv
import sys
from replay import HERE, background, idle


def rows(name):
    with (HERE / 'evidence' / f'{name}.csv').open() as src:
        result = list(csv.DictReader(src))
    for r in result:
        for k, v in r.items():
            if k not in {'split', 'panel', 'case', 'reason', 'confidence',
                         'model_conf', 'sha256'} and not k.startswith('h'):
                r[k] = int(v)
        for k in ['sha256', *(f'h{i}' for i in range(6))]:
            assert len(bytes.fromhex(r[k])) == 32
        n, a = r['n'], r['arm']
        assert r['verified'] == 6 and -1 <= a <= 5 and r['if_model'] in (6, a)
        assert 0 <= r['sample'] <= min(n, 4096) and 0 <= r['probes'] <= 1024
        assert r['if_model'] != 6 or 4096 <= n <= 8*1024**2
        actual = [n] + [r[f'b{i}'] for i in range(6)]
        assert min(actual[1:]) >= 16
        assert r['frame'] == actual[a+1] and r['price'] == min(n, actual[a+1])
        assert r['baseline'] == min(n, r['b4']) and r['delta'] == r['price']-r['baseline']
        assert r['oracle'] == min(actual) and r['best'] == actual.index(min(actual))-1
        assert r['regret'] == r['price']-r['oracle'] >= 0
        r['distinct'] = any(min(n, z) > r['oracle'] for z in actual[1:])
    return result


def summarize(name, axis, label, group):
    totals = {k: sum(r[k] for r in group)
              for k in ('n', 'frame', 'baseline', 'price', 'delta', 'oracle', 'regret')}
    worst = max(group, key=lambda r: r['regret'])
    loss = max(group, key=lambda r: r['delta'])
    choices = Counter(r['arm'] for r in group)
    return dict(table=name, axis=axis, label=label, count=len(group), **totals,
                wins=sum(r['delta'] < 0 for r in group),
                losses=sum(r['delta'] > 0 for r in group),
                ties=sum(r['delta'] == 0 for r in group),
                hits=sum(not r['regret'] for r in group),
                distinct=sum(r['distinct'] for r in group),
                distinct_hits=sum(r['distinct'] and not r['regret'] for r in group),
                worst_gap=worst['regret'], worst=worst['case'] if worst['regret'] else '-',
                worst_loss=max(loss['delta'], 0), loser=loss['case'] if loss['delta'] > 0 else '-',
                max_inspected=max(r['sample']+r['probes'] for r in group),
                bypass=choices[-1], false_bypass=sum(r['arm'] == -1 and r['regret'] > 0
                                                    for r in group),
                **{f'p{a}': choices[a] for a in range(6)},
                model_proposals=sum(r['if_model'] == 6 for r in group))


def main():
    if not __debug__:
        raise SystemExit('requires Python assertions')
    background()
    idle()
    tables = {k: rows(k) for k in ['attempt1', 'attempt2', 'fit', 'transfer', 'stress']}
    assert [len(g) for g in tables.values()] == [25, 31, 31, 20, 3]
    fit = {r['sha256']: r for r in tables['fit']}
    assert len(fit) == 31
    transfer = {r['sha256'] for r in tables['transfer']}
    assert len(transfer) == 20 and not transfer.intersection(fit)
    for name in ['attempt1', 'attempt2']:
        for r in tables[name]:
            ref = fit[r['sha256']]
            for a in range(6):
                assert r[f'b{a}'] == ref[f'b{a}'] and r[f'h{a}'] == ref[f'h{a}']
    with (HERE.parent / 'phase4b/evidence/final.csv').open() as src:
        for row, r in zip(csv.DictReader(src), tables['fit']):
            assert r['case'] == row['name'] and r['n'] == int(row['n'])
            for a, arm in enumerate(['small', 'large', 'auto', 'copy', 'predict', 'mean']):
                assert r[f'b{a}'] == int(row[arm+'_frame'])
    writer = None
    for name, data in tables.items():
        assert all(r['split'] == ('fit' if name.startswith('attempt') else name) for r in data)
        for axis in ['panel', 'confidence']:
            for label in sorted({r[axis] for r in data}):
                summary = summarize(name, axis, label, [r for r in data if r[axis] == label])
                if writer is None:
                    writer = csv.DictWriter(sys.stdout, fieldnames=list(summary), lineterminator='\n')
                    writer.writeheader()
                writer.writerow(summary)


if __name__ == '__main__':
    main()
