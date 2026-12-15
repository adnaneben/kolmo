"""Reconcile the locked line 216 record against the pinned comparison manifest. No codec calls."""
import csv
import hashlib
import itertools
import math
import random
import subprocess
import sys
from datetime import datetime
from pathlib import Path
from statistics import median

HERE = Path(__file__).resolve().parent
OPS = ('x4_enc', 'x4_dec')
THREADS = ('1', '4', '10')
ROUNDS = range(1, 6)
PIN = {
    'rows.tsv': 'cff785b426a74f6bf40c189543c3d5c98b8f4f941b9f37546e966c30a430784b',
    'run_paired.py': '3e0a6eecd0e9d2ac6220e38f6223377b6b0769e4903e2f919be9c4c16620e6d6',
    'kq.py': '0be9c95ba39f24c197e186f8ec14255dfa7d62952c68e9a4abbc690f745f2545',
}


def require(test, detail):
    if not test:
        raise ValueError(detail)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def fnv(data):
    h = 1469598103934665603
    for b in data:
        h = ((h ^ b) * 1099511628211) & 0xffffffffffffffff
    return f'{h:016x}'


def tsv(path):
    with path.open() as f:
        return list(csv.DictReader(f, delimiter='\t'))


def verify(run, panel):
    for name, sha in PIN.items():
        require(digest((run / name).read_bytes()) == sha, name)
    spec = (panel / 'cells.tsv').read_bytes()
    require(digest(spec) == '10b9358120a397e9ec42f2f1d99f6244a19759a57dc272e5f65b9067b44caa14', 'spec')
    script = HERE.parent / 'paired/handoff.py'
    require(spec == subprocess.check_output([sys.executable, str(script), str(panel)]), 'control package')
    require('DRY=False rounds=5 seed=260519 load_max=4 max_seconds=2700' in
            (run / 'run-env.txt').read_text().splitlines()[0], 'run parameters')
    require((run / 'END').read_text().strip() ==
            '2026-12-14T20:55:43Z rows=1140 reason=complete post_hash_bad=[]', 'incomplete')
    require(not tsv(run / 'declines.tsv'), 'unexpected timed decline')
    require(len(list((run / 'raw').glob('*.out'))) == 1140, 'raw output count')
    cases = {r['raw'].split('.')[0]: r for r in tsv(panel / 'cells.tsv')}
    hashes, checks = {}, []
    for i, r in cases.items():
        raw = (panel / r['raw']).read_bytes()
        require(len(raw) == int(r['n']) and digest(raw) == r['raw_sha256'], i)
        hashes[i, 'raw'] = fnv(raw)
        for arm in r['arms'].split():
            checks.extend(f'check {i} {arm} {op} rc=0' for op in OPS)
            if arm.endswith('2'):
                continue
            ext = {'M': 'M.kolmo', 'H': 'H.p4x', 'C': 'C.block'}[arm]
            frame = (run / 'work/pre' / f'{i}.{ext}').read_bytes()
            require(len(frame) == int(r[arm+'_bytes']) and digest(frame) == r[arm+'_sha256'], (i, arm))
            hashes[i, arm] = fnv(frame)
    log = [line.strip() for line in (run / 'checks.log').read_text().splitlines()]
    require(log == checks + ['post-run hashes: ALL UNCHANGED'], 'preflight')
    return cases, hashes


def schedule(cases):
    groups = list(itertools.product(cases, OPS, THREADS))
    for j in ROUNDS:
        order = groups.copy()
        random.Random(260519 * 100 + j).shuffle(order)
        for pos, (i, op, t) in enumerate(order):
            arms = cases[i]['arms'].split()
            off = (pos + j - 1) % len(arms)
            rotated = arms[off:] + arms[:off]
            for arm in rotated if j % 2 else rotated[::-1]:
                yield j, i, op, t, arm


def observations(run, cases, hashes):
    data = {}
    rows = tsv(run / 'rows.tsv')
    keys = list(schedule(cases))
    require(len(rows) == len(keys) == 1140, 'cell count')
    previous = '2026-12-14T20:49:06Z'
    for row, (j, i, op, t, a) in zip(rows, keys):
        key = (i, op, t, j)
        r, base = cases[i], a[0]
        require([row[k] for k in ('round', 'input', 'op', 'threads', 'arm', 'case')] ==
                [str(j), i, op, t, a, r['case']], key)
        require(row['rc'] == '0' and row['restored'] == row['bytes_ok'] == '1', key)
        datetime.strptime(row['utc'], '%Y-%m-%dT%H:%M:%SZ')
        require(previous <= row['utc'] <= '2026-12-14T20:55:43Z', key)
        previous = row['utc']
        require(all(0 <= float(row[k]) < 4 for k in ('load1_before', 'load1_after')), key)
        meta = dict(s.split('=', 1) for s in row['note'].split(','))
        require(meta['raw_fnv'] == hashes[i, 'raw'] and meta['raw'] == r['n'] and meta['p4x'] == base, key)
        require(row['frame_bytes'] == row['expect_frame_bytes'] == meta['frame'] == r[base+'_bytes'], key)
        require(row['out_bytes'] == (row['frame_bytes'] if op == 'x4_enc' else r['n']), key)
        require(row['frame_fnv'] == hashes[i, base] == meta['frame_fnv'], key)
        line = (run / 'raw' / f'{j}.{i}.{op}.T{t}.{a}.out').read_text().strip().split('\t')
        fields = ('op', 'threads', 'wall_s', 'cpu_s', 'peak_rss_bytes', 'out_bytes', 'restored', 'note')
        require(line == [row[k] for k in fields], key)
        metrics = dict(wall_ms=1000*float(row['wall_s']), cpu_ms=1000*float(row['cpu_s']),
                       rss_B=int(row['peak_rss_bytes']), process_ms=1000*float(row['proc_wall_s']))
        require(all(math.isfinite(x) and x > 0 for x in metrics.values()), key)
        data.setdefault(key, {})[a] = metrics
    require(len(data) == 240, 'group count')
    print('Verified', len(rows), 'rows, max load', max(float(r[k]) for r in rows for k in ('load1_before','load1_after')))
    return data


def phase(groups, a):
    twin = a+'2'
    def ratios(x, y, m='wall_ms'):
        return [g[x][m] / g[y][m] for g in groups]
    out = dict(orders=len({tuple(g) for g in groups}))
    require(out['orders'] >= 3, 'rotation')
    for metric in groups[0]['H']:
        for x, label in [('H','H'), (a,'base'), (twin,'twin')]:
            out[label+'_'+metric] = median(g[x][metric] for g in groups)
        out[metric+'_ratio'] = median(ratios('H', a, metric))
    noise = max(abs(x - 1) for x in ratios(twin, a))
    v, w = out['wall_ms_ratio'], median(ratios('H', twin))
    if min(out[k+'_wall_ms'] for k in ('H', 'base', 'twin')) < 1:
        effect = 'short'
    elif min(abs(v-1), abs(w-1)) <= noise or (v-1)*(w-1) <= 0:
        effect = 'noise'
    else:
        effect = 'slower' if v > 1 else 'faster'
    out.update(H_over_twin=w, twin_over_base=median(ratios(twin, a)), worst_noise=noise,
               observed=effect, rss_delta_B=median(g['H']['rss_B']-g[a]['rss_B'] for g in groups))
    return out


def tables(data, cases):
    phases, pairs, scaling = [], [], []
    for i, t in itertools.product(cases, THREADS):
        for a in ('M', 'C'):
            if a not in cases[i]['arms'].split():
                continue
            tags = dict(input=i, threads=t, control=a)
            for op in OPS:
                groups = [data[i, op, t, j] for j in ROUNDS]
                phases.append(dict(**tags, op=op, **phase(groups, a)))
            def summed(j, arm):
                return sum(data[i, op, t, j][arm]['wall_ms'] for op in OPS)
            pairs.append(dict(**tags, H_minus_control_B=int(cases[i]['H_bytes'])-int(cases[i][a+'_bytes']),
                              combined_ratio=median(summed(j, 'H')/summed(j, a) for j in ROUNDS),
                              short=int(any(r['observed']=='short' for r in phases[-2:])),
                              max_RSS_ratio=max(r['rss_B_ratio'] for r in phases[-2:]),
                              max_RSS_delta_B=max(r['rss_delta_B'] for r in phases[-2:])))
        if t != '1':
            for op, arm in itertools.product(OPS, cases[i]['arms'].split()):
                def wall(k, j):
                    return data[i, op, k, j][arm]['wall_ms']
                scaling.append(dict(input=i, op=op, arm=arm, threads=t,
                                    speedup=median(wall('1', j)/wall(t, j) for j in ROUNDS),
                                    short=int(min(median(wall(k, j) for j in ROUNDS) for k in ('1', t)) < 1)))
    return [('phases', phases), ('combined', pairs), ('scaling', scaling)]


def main(run, panel, out):
    cases, hashes = verify(run, panel)
    data = observations(run, cases, hashes)
    out.mkdir(parents=True, exist_ok=True)
    for name, rows in tables(data, cases):
        with (out / (name+'.csv')).open('x', newline='') as f:
            w = csv.DictWriter(f, fieldnames=list(rows[0]), lineterminator='\n')
            w.writeheader()
            for row in rows:
                w.writerow({k:round(v, 8) if isinstance(v, float) else v for k,v in row.items()})


if __name__ == '__main__':
    main(*map(Path, sys.argv[1:]))
