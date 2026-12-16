"""Offline test of the E-m5 resume rules in screen.py and fixed.py (2026-12-16).

    python3 -B research/native59/phase4i/ledger_test.py

Native calls, inputs and cells are replaced by fakes; nothing is built or timed.
A cell that fails mid-run must be marked blocked on restart and never re-run.
"""
# SPDX-License-Identifier: Apache-2.0
import json
import sys
import tempfile
from pathlib import Path

if not __debug__:
    raise SystemExit('ledger_test.py: refusing python -O')
P = Path(__file__).resolve().parent
sys.path.insert(0, str(P))
import screen  # noqa: E402
import fixed  # noqa: E402

calls = []
crash = {"on": None}
ok = []


def check(cond, label):
    ok.append(cond)
    print("ok  " if cond else "FAIL", label, flush=True)


class Boom(Exception):
    pass


def fake_generate(key, locked=False):
    return b"x" * 64


def fake_cell(item, x, system, level, t, rebuild=False, mem=1 << 30, path='buffer'):
    return dict(id=f"{item['id']}|{system}|{level}|{t}|{int(rebuild)}", key=item['id'], system=system,
                level=level, t=t, memory=mem)


def fake_system(d, r, x, role=None, policy=0, private=False, scalar=False):
    calls.append(r['id'])
    if crash["on"] == r['id']:
        raise Boom(r['id'])
    return dict(id=r['id'], wire='w%d' % r['level'], gate='pass', size=1), b"f"


def fake_direct(d, item, x, k):
    calls.append(item['id'] + '|' + k)
    if crash["on"] == item['id'] + '|' + k:
        raise Boom(k)
    return dict(arm=k, size=1)


catalog = [dict(id='i1', seed=1, split='dev'), dict(id='i2', seed=2, split='dev')]
for mod in (screen, fixed):
    mod.panel.catalog = lambda split: catalog
    mod.panel.generate = fake_generate
    mod.cell = fake_cell
    mod.system = fake_system
    mod.direct = fake_direct

with tempfile.TemporaryDirectory() as t:
    d = Path(t) / 'lab'
    d.mkdir()
    out = Path(t) / 'out' / 'dev'
    # screen.py, direct kind: crash on one cell, restart, it must be blocked, not re-run
    crash["on"] = 'i1|E1'
    try:
        screen.sweep(d, 'dev', 0, 2, 'direct')
        check(False, 'crash propagates')
    except Boom:
        check(True, 'native failure stops the sweep')
    crash["on"] = None
    first = list(calls)
    calls.clear()
    try:
        screen.sweep(d, 'dev', 0, 2, 'direct')
        check(False, 'restart reports blocked items')
    except SystemExit as e:
        check('blocked' in str(e) and 'i1.direct' in str(e), f'restart exits nonzero naming the blocked item: {e}')
    check('i1|E1' not in calls, 'attempted-but-unfinished cell is not re-run')
    check(not any(c in first and c.startswith('i1|') and c != 'i1|E1' for c in calls), 'cells with results are skipped')
    check(not (out / 'i1.direct').exists() and (out / 'i2.direct').exists(), 'blocked item not finalized; clean item finalized')
    led = [json.loads(s) for s in (out / 'i1.direct.attempts').read_text().splitlines()]
    check([r['event'] for r in led if r['id'] == 'E1'] == ['attempt', 'blocked'], 'ledger shows attempt then blocked')
    check(all('t0' in r for r in led if r['event'] == 'attempt'), 'attempts carry a UTC start time')
    calls.clear()
    try:
        screen.sweep(d, 'dev', 0, 2, 'direct')
    except SystemExit:
        pass
    check('i1|E1' not in calls and calls == [], 'second restart still does not re-run; no duplicate blocked records')
    led2 = [json.loads(s) for s in (out / 'i1.direct.attempts').read_text().splitlines()]
    check(len(led2) == len(led), 'ledger unchanged on repeat restart')
    # screen.py stock kind runs cleanly end to end
    calls.clear()
    screen.PINS = ('M',)
    screen.sweep(d, 'dev', 0, 1, 'stock')
    check((out / 'i1.stock').exists() and len(calls) == 60, f'stock sweep completes ({len(calls)} calls)')
    # fixed.py: needs an I-arm file for dev; crash then restart
    for item in catalog:
        rows = [dict(plan=dict(id=fake_cell(item, b'', 'IM', l, t)['id']), obs=dict(id='z', gate='fail', size=1, wire='w%d' % l, restored='r', blocks=[],
                     alternatives=[dict(arm='fixed', wire='w%d' % l)]))
                for l in range(1, 11) for t in (1, 4, 10)]
        (out / (item['id'] + '.IM')).write_text(''.join(json.dumps(r) + '\n' for r in rows))
    fixed.bounds = lambda d, r, x, f: {}
    real_system = fixed.system
    def sys2(d, r, x, role=None, policy=0, private=False, scalar=False):
        o, f = real_system(d, r, x, role, policy, private, scalar)
        return o, f
    fixed.system = sys2
    crash["on"] = fake_cell(catalog[1], b'', 'PM', 8, 4)['id']
    calls.clear()
    try:
        fixed.evaluate(d, 'dev', 'M')
        check(False, 'fixed crash propagates')
    except Boom:
        check(True, 'fixed.py: native failure stops the run')
    crash["on"] = None
    calls.clear()
    try:
        fixed.evaluate(d, 'dev', 'M')
        check(False, 'fixed restart reports blocked')
    except SystemExit as e:
        check('i2.PM' in str(e), f'fixed.py restart exits nonzero naming the blocked item: {e}')
    check(fake_cell(catalog[1], b'', 'PM', 8, 4)['id'] not in calls, 'fixed.py does not re-run the unfinished cell')
    check((out / 'i1.PM').exists() and not (out / 'i2.PM').exists(), 'fixed.py finalizes only the clean item')

print('PASSED' if all(ok) else 'FAILED', sum(ok), 'of', len(ok))
sys.exit(0 if all(ok) else 1)
