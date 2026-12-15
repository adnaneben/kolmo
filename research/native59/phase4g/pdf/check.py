"""Cross-check records within and across the guarded replay batches."""
import csv
import re
from pathlib import Path
import sys

import background  # require background QoS under Darwin

if not __debug__:
    raise RuntimeError('assertions required')

root = Path(sys.argv[1])
groups = {}


def records(group):
    with (root / (group + '.csv')).open() as f:
        for row in csv.DictReader(f):
            assert not any(k is None or v is None for k, v in row.items())
            for field in ('input_sha256', 'output_sha256'):
                assert re.fullmatch('[0-9a-f]{64}', row[field])
            yield row


def group_frames(group):
    entries = {}
    for row in records(group):
        key = row['case'], int(row['threads']), int(row['cap'])
        mode = row['policy']
        assert mode not in entries.setdefault(key, {})
        assert int(row['declared']) <= key[-1]
        entries[key][mode] = row
    return entries


public_total = dict(stock3=0, stockU=0, stockUe=0, fit=0)
for group in ('anchors', 'threads', 'public', 'settings', 'repeats', 'caps', 'declines'):
    for key, rows in group_frames(group).items():
        assert key not in groups
        groups[key] = rows
        if group == 'public':
            for mode in public_total:
                public_total[mode] += int(rows[mode]['bytes'])
            assert rows['fit']['diff_hits'] == rows['fit']['exact_hits'] == '0'
        assert {'stock3', 'stockU', 'stockUe', 'fit'} <= set(rows)
        assert len({r['input_sha256'] for r in rows.values()}) == 1
        assert int(rows['fit']['bytes']) <= int(rows['stockUe']['bytes']) <= int(rows['stockU']['bytes'])
        if not int(rows['fit']['swaps']):
            assert rows['fit']['output_sha256'] == rows['stockUe']['output_sha256']
        if key[1] > 1:
            one = groups[key[0], 1, key[2]]
            for mode, row in rows.items():
                assert row['output_sha256'] == one[mode]['output_sha256']
        if 'first' in rows:
            assert rows['first']['output_sha256'] == rows['stockUe']['output_sha256']
        print(group, *key, rows['stockUe']['bytes'], rows['fit']['bytes'])

assert public_total == dict(stock3=483865, stockU=472949, stockUe=286438, fit=286438)
for name, expected in [('page', (17845, 708, 708)), ('AB', (17483, 401, 401)),
                       ('BA', (402, 402, 402)), ('AC', (30727, 30727, 482))]:
    rows = groups[name, 1, 512 << 20]
    assert tuple(int(rows[k]['bytes']) for k in ('stockUe', 'reserve', 'fit')) == expected
    assert int(rows['fit']['stored']) >= int(rows['first']['stored'])
    if name != 'BA':
        assert int(rows['reserve']['scans']) == 2 and int(rows['fit']['scans']) == 1
    if name == 'AC':
        assert int(rows['reserve']['stored']) == 0 and int(rows['half']['stored']) == 1305

layouts = {}
for row in records('layouts'):
    assert row['policy'] not in layouts.setdefault(row['case'], {})
    layouts[row['case']][row['policy']] = row

with (Path(__file__).resolve().parents[2] / 'phase4cdef/pdf-repeat/evidence/ways2.csv').open() as f:
    for old in csv.DictReader(f):
        new = layouts[old['case']]['repeat']
        assert (old['input_sha256'], old['pdx_sha256']) == (new['input_sha256'], new['output_sha256'])
        for a, b in [('calls', 'searches'), ('trials', 'trials'), ('hits', 'exact_hits'),
                     ('work', 'work'), ('waste', 'waste'), ('layout', 'layout')]:
            assert old[a] == new[b], (old['case'], a)

for name, rows in layouts.items():
    assert len(rows) == 5
    fit = rows['fit']
    if fit['swaps'] == '0':
        assert fit['output_sha256'] == rows['first']['output_sha256']
    if name.endswith('.pdf'):
        assert fit['exact_hits'] == fit['diff_hits'] == '0'
    assert int(fit['stored']) >= int(rows['first']['stored'])
    assert int(fit['rebuilt']) >= int(rows['first']['rebuilt'])
    assert int(fit['layout']) <= int(fit['ceiling'])
assert int(layouts['flushed']['fit']['diff_hits']) > 0
print('frames', sum(map(len, groups.values())), 'layouts', sum(map(len, layouts.values())))

for name, stock, fit in [('page', 33554432, 61539104), ('AB', 33554432, 61539104),
                         ('BA', 61539104, 61539104), ('AC', 36591392, 94906304)]:
    rows = groups[name, 1, 512 << 20]
    assert (int(rows['stockUe']['declared']), int(rows['fit']['declared'])) == (stock, fit)

for key, rows in group_frames('proof').items():
    assert rows['proved']['scans'] == '1'
    assert rows['proved']['output_sha256'] == rows['reserve' if key[0] == 'sync' else 'fit']['output_sha256']
    for mode in ('stockUe', 'fit'):
        assert rows[mode]['output_sha256'] == groups[key][mode]['output_sha256']
    if key[0] == 'sync':
        assert rows['fit']['attempts'] == '1' and rows['fit']['swaps'] == '0'
        assert rows['proved']['reflate'] == rows['proved']['swaps'] == '1'
        assert int(rows['proved']['stored']) > int(rows['fit']['stored'])
        assert int(rows['proved']['declared']) > int(rows['stockUe']['declared'])
        assert int(rows['proved']['bytes']) < int(rows['stockUe']['bytes'])
for row in records('diff_boundary'):
    assert row['krf_calls'] == '1' and row['swaps'] == ('0' if row['case'] == 'diff-1' else '1')
for name in ('page', 'AC'):
    floor = groups[name, 1, 256 << 20]
    assert floor['fit']['output_sha256'] == floor['stockUe']['output_sha256']
    assert floor['fit']['swaps'] == '1' and floor['fit']['pdf'] == '0'

sanitized = list(records('sanitized'))
assert len(sanitized) == 10
assert sum(int(r['swaps']) for r in sanitized) == 4
assert {r['case'] for r in sanitized if r['attempts'] == '1' and r['swaps'] == '0'} == {'sync', 'diff-1'}
for name, before, after, need in [
        ('level1', 56202, 399, 61539104), ('level9', 16523, 400, 61539104),
        ('fixed', 1714, 1714, 103496064), ('reverse_page', 707, 707, 61539104),
        ('ac_page', 31110, 792, 94906304)]:
    rows = groups[name, 1, 512 << 20]
    assert int(rows['stockUe']['bytes']) == before and int(rows['fit']['bytes']) == after
    assert int(rows['fit']['declared']) == need
assert groups['page', 1, 260 << 20]['fit']['output_sha256'] == groups['page', 1, 512 << 20]['fit']['output_sha256']
for name in ('bad', 'chain', 'ascii', 'unsupported', 'mixed', 'indirect'):
    row = groups[name, 1, 512 << 20]['fit']
    assert row['attempts'] == row['pdf'] == '0'
