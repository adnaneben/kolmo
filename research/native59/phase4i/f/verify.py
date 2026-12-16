# SPDX-License-Identifier: Apache-2.0
"""Reconcile every trace event and wire record before deduplicating vectors."""
from collections import Counter, defaultdict
from pathlib import Path
from hashlib import sha256
import csv
import struct
import sys

if not __debug__:
    raise RuntimeError("assertions required")
base = Path(sys.argv[1])
dest = base / "evidence"
dest.mkdir(exist_ok=True)


def read(name):
    with (base / name).open() as f:
        return [{k: (v if k == 'site' else int(v)) for k, v in r.items()}
                for r in csv.DictReader(f)]


def write(name, rows):
    with (dest / name).open("w") as f:
        out = csv.DictWriter(f, fieldnames=rows[0], lineterminator='\n')
        out.writeheader()
        out.writerows(rows)


def digest(b):
    return sha256(b).hexdigest() if b else '-'


batches, events = read('batches.csv'), read('trace.csv')
jobs = defaultdict(list)
trace = {}
for r in events:
    key = (r['batch'], r['id'], r['attempt'])
    assert key not in trace
    trace[key] = r
    jobs[key[0]].append(r)

# Binary order across threads is intentionally free. Compare keyed hashes
# with the ten ordinary workers and the adjacent exact KRANS records.
seen = set()
wire = {}
probes = {}
with (base / 'verify.bin').open('rb') as f:
    def take(n):
        b = f.read(n)
        assert len(b) == n
        return digest(b)

    while header := f.read(36):
        kind, who, step, n, z, ok, denied, b, a = struct.unpack("<9I", header)
        key = (b, who, a)
        sig = (n, z, take(n), take(z), take(n if ok else 0))
        assert not ok or (z and sig[2] == sig[4])
        if kind:
            assert kind == 1 and key not in seen
            seen.add(key)
            event = trace[key]
            assert [event[k] for k in ('step', 'z', 'ok', 'denied')] == [step, z, ok, denied]
            wire[key] = sig
        else:
            assert who == b == denied == 0 and ok and (step, a) not in probes
            probes[step, a] = sig

assert seen == set(trace)
assert len(probes) == 16
reference = next(b['batch'] for b in batches if b['team'] == 10 and not b['short'] and not b['trim'])
manifest = []
for k in range(8):
    assert probes[k, 0] == probes[k, 1]
    for who in range(-1, 10):
        n, z, before, encoded, after = probes[k, 0] if who < 0 else wire[reference, who, k]
        assert who or probes[k, 0][2] == before
        manifest.append(dict(codec='KRANS' if who < 0 else 'KLZH2', worker=max(0, who), step=k,
                             raw=n, bytes=z, input_sha256=before, payload_sha256=encoded,
                             restored_sha256=after))
for key, (n, z, before, encoded, after) in wire.items():
    r = trace[key]
    expected = wire[reference, key[1], r['step']]
    assert n == expected[0] and before == expected[2]
    if z:
        assert (z, encoded) == (expected[1], expected[3])
    if not r['denied']:
        assert wire[key] == expected
write('vectors.csv', manifest)

normal, faults, lifetimes = [], [], []
for b in batches:
    batch = b['batch']
    rows = jobs[batch]
    n, count, grant, fault = (b[k] for k in ('team', 'asked', 'granted', 'fault'))
    assert len(rows) == grant*(8+bool(fault))
    assert b['cap'] == n*(b['buffers_each'] + b['codec_each'] + b['stack_cushion_each']) - b['short']
    assert b['held'] == n*b['stack_cushion_each'] + grant*(b['buffers_each'] + b['codec_each'])
    assert b['held'] <= b['cap'] and grant == count - (b['short'] and not b['first'])
    assert sum(bool(r['denied']) for r in rows) == bool(fault)
    gates, idles = Counter(), Counter()
    for r in rows:
        a = r['attempt']
        assert r['before'] == (trace[batch, r['id'], a-1]['idle'] if a else 0)
        assert max(r['gate'], r['after'], r['before'], r['decode_peak']) <= r['peak'] <= b['codec_each']
        assert r['idle'] == (0 if b['trim'] else r['after'])
        gates[a] += r['gate']
        idles[a] += r['idle']
    totals = dict(peak_gate=max(gates.values(), default=0),
                  peak_idle=max(idles.values(), default=0),
                  max_job_peak=max((r['peak'] for r in rows), default=0))
    totals.update({k: sum(r[k] for r in rows) for k in ('calls', 'requested', 'trials', 'reused', 'ok')})
    totals['declined'] = sum(not r['z'] for r in rows)
    if not fault:
        normal.append({**b, **totals})
        if n == 10 and not b['short']:
            lifetimes.extend(dict(trim=b['trim'], **r) for r in rows if r['id'] == 0)
        continue
    failed = next(r for r in rows if r['denied'])
    assert failed['id'] == 0 and not failed['retry']
    a = failed['attempt']
    peer = trace[batch, 1, a]
    retry = trace[batch, 0, a+1]
    assert peer['gate'] > 0 and retry['retry'] and retry['step'] == failed['step']
    assert retry['ok'] == bool(wire[reference, 0, failed['step']][1])
    result = ('preserved' if failed['ok'] else 'read_failed' if failed['z'] else
              'pack_failed' if retry['z'] else 'already_declined')
    faults.append(dict(ordinal=fault, step=a, site=failed['site'], denied=failed['denied'],
                       outcome=result, concurrent_heap=gates[a], peer_heap=peer['gate'],
                       fault_peak=failed['peak'], retained=failed['idle'], retry_bytes=retry['z'],
                       retry_retained=retry['idle'], peer_bytes=peer['z'], **totals))

assert len(normal) == 22 and len(lifetimes) == 16
assert [f['ordinal'] for f in faults] == list(range(1, 1+sum(
    r['calls'] for r in lifetimes if not r['trim'])))
write('schedules.csv', normal)
write('lifetime.csv', lifetimes)
write('faults.csv', faults)
with (dest / 'summary.txt').open('w') as f:
    print('trace_sha256', digest((base / 'trace.csv').read_bytes()), file=f)
    print('batches_sha256', digest((base / 'batches.csv').read_bytes()), file=f)
    print('adjacent_success', len(probes), 'overlap_decline', len(probes),
          'short_decline', len(probes), file=f)
    print('klzh2', len(events), 'payloads', sum(bool(r['z']) for r in events),
          'reads', sum(r['ok'] for r in events), file=f)
    print('faults', len(faults), sorted(Counter(r['outcome'] for r in faults).items()), file=f)
print((dest / 'summary.txt').read_text(), end='')
