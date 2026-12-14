#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Reconcile Claude's 58th run. Reads evidence only, never launches a codec."""
import csv
import datetime
import hashlib
import itertools
import random
import sys
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent
CORE = '189f637392c3a23ee45e6ba3f54c48ef11b15787'
CASES = (3, 4, 5, 11, 13, 15, 17, 40)
ARMS = ('A', 'A2', 'G', 'H')
THREADS = (1, 4, 10)
OPS = ('x4_enc', 'x4_dec')
ROUNDS = range(1, 6)


def table(p):
    with p.open() as f:
        return list(csv.DictReader(f, delimiter='\t' if p.suffix == '.tsv' else ','))


def write(p, rows):
    with p.open('w') as f:
        w = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator='\n')
        w.writeheader()
        for row in rows:
            w.writerow({k: f'{v:.6f}' if isinstance(v, float) else v for k, v in row.items()})


def pinned(path, want):
    data = path.read_bytes()
    if hashlib.sha256(data).hexdigest() != want:
        raise ValueError('Digest mismatch on ' + path.name)
    return data


def manifest(p, base):
    lines = p.read_text().splitlines()
    for line in lines:
        digest, name = line.split('  ')
        pinned(base / name, digest)
    return len(lines)


def fnv(data):
    # tests/independence/inputs.c uses this project-specific initial value.
    acc = 1469598103934665603
    for byte in data:
        acc = (acc ^ byte) * 1099511628211 & 0xffffffffffffffff
    return f'{acc:016x}'


def verify_files(run, bundle):
    package = bundle / 'package'
    pinned(package / 'SHA256SUMS', 'a8d9e5312ca103c9c713732694e6694ed53fdcb6934cdec49db4d43b11263748')
    pinned(bundle / 'cells.tsv', '39879620b0dc5909ed1a01cdd3a9251993a6d72d5f37b3a80b686ae1d8b0c77c')
    pinned(bundle / 'inputs.sha256', '51b912427e8d34f89d6ef0fee3cd834d445e8f05fcd2408c980c5ffcf6482f7e')
    pinned(run / 'RUNNER_SHA256SUMS', 'de5dde4247ddfa476e7b141cf9a9aa9ecc4862cf44918e937a49ba21eacbc7a0')
    pinned(run / 'rows.tsv', '76c5b292846ce8b0f3802376f59f67bb8cea2ed88a07c3c92cc45bea1d62a870')
    assert manifest(package / 'SHA256SUMS', package) == 12
    assert manifest(package / 'binaries.sha256', package) == 5
    assert manifest(package / 'source.sha256', HERE.parents[3]) == 172
    assert manifest(bundle / 'inputs.sha256', bundle) == 8
    assert manifest(run / 'RUNNER_SHA256SUMS', run) == 2
    assert (package / 'p4x-A').read_bytes() == (package / 'p4x-A2').read_bytes()
    for a in ARMS:
        assert (package / f'p4x-{a}.commit').read_text().strip() == CORE
    checks = (run / 'checks.log').read_text().splitlines()
    wanted = [f'check {i} {a} {op} rc=0' for i, a, op in itertools.product(CASES, ARMS, OPS)]
    assert [s.strip() for s in checks] == wanted + ['post-run hashes: ALL UNCHANGED']
    assert (run / 'END').read_text().strip().endswith('rows=960 reason=complete post_hash_bad=[]')
    assert not table(run / 'declines.tsv')
    env = (run / 'run-env.txt').read_text().splitlines()[0]
    assert 'DRY=False rounds=5 seed=1896373 load_max=4 max_seconds=2700' in env
    panel = table(HERE.parent / 'evidence/panel.csv')
    refs = table(HERE.parent / 'qualification/anchors/frames.tsv')
    main = {r['decoded_sha256']: r['bytes'] for r in refs if r['tool'] == 'main'}
    cells, cases = {}, []
    entries = table(bundle / 'cells.tsv')
    assert len(entries) == len(CASES)
    for i, c in zip(CASES, entries):
        r = panel[i]
        assert c['case'] == r['name'] and c['raw'] == f'{i}.bin'
        assert c['raw_sha256'] == r['sha256']
        raw = pinned(bundle / c['raw'], r['sha256'])
        assert str(len(raw)) == r['n'] == c['n']
        raw_fnv = fnv(raw)
        for a in ('A', 'G', 'H'):
            frame = pinned(run / 'work/pre' / f'{i}.{a}.p4x', c[a + '_sha256'])
            assert str(len(frame)) == c[a + '_bytes'] == r[a]
            cells[i, a] = (c['case'], c['n'], raw_fnv, r[a], fnv(frame))
        cases.append(dict(input=i, case=r['name'], n=r['n'], A=r['A'], G=r['G'], H=r['H'],
                          same_A_H=int(c['A_sha256'] == c['H_sha256']), delta_H_A=int(r['H'])-int(r['A']),
                          main_L9=main.get(r['sha256'], ''), c18_price=r['c18'], c18_rc=r['c18_rc']))
    return cells, cases


def schedule():
    groups = list(itertools.product(CASES, OPS, THREADS))
    for j in ROUNDS:
        trial = groups.copy()
        random.Random(1896373 * 100 + j).shuffle(trial)
        for pos, (i, op, t) in enumerate(trial):
            offset = (pos + j - 1) % len(ARMS)
            order = ARMS[offset:] + ARMS[:offset]
            for a in (order if j % 2 else order[::-1]):
                yield j, i, op, t, a


def read_rows(run, cells):
    result = {}
    previous = '2026-12-14T19:47:16Z'
    rows = table(run / 'rows.tsv')
    assert len(rows) == len(list((run / 'raw').glob('*.out'))) == 960
    for r, (j, i, op, t, arm) in zip(rows, schedule()):
        assert [r[k] for k in ('round', 'input', 'op', 'threads', 'arm')] == [str(j), str(i), op, str(t), arm]
        datetime.datetime.strptime(r['utc'], '%Y-%m-%dT%H:%M:%SZ')
        assert previous <= r['utc'] <= '2026-12-14T19:51:01Z'
        previous = r['utc']
        assert 0 <= float(r['load1_before']) < 4 and 0 <= float(r['load1_after']) < 4
        assert r['rc'] == '0' and r['restored'] == r['bytes_ok'] == '1'
        raw = run / 'raw' / f'{j}.{i}.{op}.T{t}.{arm}.out'
        assert raw.read_text().strip().split('\t') == [
            r[k] for k in ('op', 'threads', 'wall_s', 'cpu_s', 'peak_rss_bytes', 'out_bytes', 'restored', 'note')]
        a = 'A' if arm == 'A2' else arm
        name, n, raw_hash, z, frame_hash = cells[i, a]
        meta = dict(pair.split('=') for pair in r['note'].split(','))
        assert r['case'] == name and meta['p4x'] == a and meta['raw'] == n and meta['raw_fnv'] == raw_hash
        assert meta['frame_fnv'] == r['frame_fnv'] == frame_hash
        assert meta['frame'] == r['frame_bytes'] == r['expect_frame_bytes'] == z
        assert r['out_bytes'] == (z if op == 'x4_enc' else n)
        row = dict(wall=float(r['wall_s']) * 1000, cpu=float(r['cpu_s']) * 1000, rss=int(r['peak_rss_bytes']))
        assert all(v > 0 for v in row.values())
        result.setdefault((i, t, op, j), {})[arm] = row
    assert len(result) == 240 and all(len(s) == 4 for s in result.values())
    print('Maximum recorded load', max(float(r[k]) for r in rows for k in ('load1_before', 'load1_after')))
    return result


def paired(group):
    def pairs(num, den, metric='wall'):
        return [g[num][metric] / g[den][metric] for g in group]

    out = dict(orders=len({tuple(g) for g in group}))
    for k in ('wall', 'cpu', 'rss'):
        for a in ARMS:
            out[f'{a}_{k}'] = median(g[a][k] for g in group)
        for a, b in (('A2', 'A'), ('G', 'A'), ('H', 'A'), ('H', 'A2'), ('H', 'G')):
            out[f'{k}_{a}_over_{b}'] = median(pairs(a, b, k))
    out['aa_worst_abs_pct'] = max(abs(v-1) for v in pairs('A2', 'A')) * 100
    out['min_arm_below_ms'] = int(min(out[f'{a}_wall'] for a in ARMS) < 1)
    out['controls_below_ms'] = int(min(out[f'{a}_wall'] for a in ('A', 'A2', 'H')) < 1)
    out['H_slower_both_count'] = sum(g['H']['wall'] > max(g['A']['wall'], g['A2']['wall']) for g in group)
    out['H_minus_A_rss'] = median(g['H']['rss'] - g['A']['rss'] for g in group)
    out['H_rss_excess'] = int(out['rss_H_over_A'] > 1.10 and out['H_minus_A_rss'] > 4 * 2**20)
    return out


def summarize(result, cases):
    phases, combined = [], []
    for case, t in itertools.product(cases, THREADS):
        i = case['input']
        groups = {}
        for op in OPS:
            g = [result[i, t, op, j] for j in ROUNDS]
            p = paired(g)
            p['H_T1_over_T'] = median(result[i, 1, op, j]['H']['wall'] / result[i, t, op, j]['H']['wall']
                                       for j in ROUNDS)
            phases.append(dict(input=i, T=t, op=op, **p))
            groups[op] = p
        enc, dec = (groups[op] for op in OPS)
        def latency(arm, j):
            return sum(result[i, t, op, j][arm]['wall'] for op in OPS)
        lat = median(latency('H', j) / latency('A', j) for j in ROUNDS)
        combined.append(dict(
            input=i, T=t, bytes=int(case['H'])/int(case['A']),
            enc=1/enc['wall_H_over_A'], dec=1/dec['wall_H_over_A'], lat=lat, comb=1/lat,
            rss=max(enc['rss_H_over_A'], dec['rss_H_over_A']),
            rss_excess=max(enc['H_rss_excess'], dec['H_rss_excess']),
            any_sub_ms=max(enc['min_arm_below_ms'], dec['min_arm_below_ms']),
            worst_control_pct=max(enc['aa_worst_abs_pct'], dec['aa_worst_abs_pct'])))
    return phases, combined


def main(run, bundle, dest):
    if not __debug__:
        raise RuntimeError('Assertions required')
    cells, cases = verify_files(run, bundle)
    result = read_rows(run, cells)
    phases, combined = summarize(result, cases)
    dest.mkdir(exist_ok=True, parents=True)
    for name, records in [('cases', cases), ('paired', phases), ('combined', combined)]:
        write(dest / (name + '.csv'), records)
    print('960 rows verified, 48 direction groups and 24 conditions')


if __name__ == '__main__':
    if len(sys.argv) != 4:
        raise SystemExit('usage: audit.py S58_RUN VERIFIED_BUNDLE OUTPUT_DIR')
    main(*map(Path, sys.argv[1:]))
