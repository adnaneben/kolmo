"""Bind result rows to the binaries that produced them (finding D160-1, 2026-12-16).

Each runner that skips a cell whose result file exists records `exe`, a map
from binary path (relative to the folder holding the row) to SHA-256, in every
row. It reuses an existing row only when that map equals the current binaries,
and refuses otherwise. collect.py checks every row against the binaries
present at collection. The committed evidence/*.jsonl rows predate this and
carry no such map.
"""
# SPDX-License-Identifier: Apache-2.0
from hashlib import sha256
import json
import os
from pathlib import Path

if not __debug__:
    raise SystemExit('research/native59/phase4h/identity.py: refusing python -O')

_digests = {}


def identity(base, paths):
    """{path relative to base: sha256} for each binary."""
    out = {}
    for path in paths:
        real = os.path.realpath(path)
        info = os.stat(real)
        key = (real, info.st_ino, info.st_size, info.st_mtime_ns)
        if key not in _digests:
            _digests[key] = sha256(Path(real).read_bytes()).hexdigest()
        out[os.path.relpath(path, base)] = _digests[key]
    return out


def reuse(path, exe):
    """False when no row exists. True when the row was made by exactly these binaries. Refuses otherwise."""
    path = Path(path)
    if not path.exists():
        return False
    row = json.loads(path.read_text())
    if row.get('exe') != exe:
        raise SystemExit(f'{path} was produced by other binaries, or before rows recorded them. '
                         'Use a fresh scratch directory instead of reusing it (finding D160-1).')
    return True


def bound(folder, row):
    """Refuse a row whose recorded binaries are missing or differ from the files in folder now."""
    exe = row.get('exe')
    if not isinstance(exe, dict) or not exe:
        raise SystemExit(f'row {row.get("key")}/{row.get("arm")} records no binary digests (finding D160-1)')
    now = identity(folder, [Path(folder) / rel for rel in exe])
    if now != exe:
        raise SystemExit(f'row {row.get("key")}/{row.get("arm")} was produced by different binaries')


def self_test():
    """python3 -B identity.py --self-test: offline, temporary files only."""
    import tempfile

    def refused(fn, *args):
        try:
            fn(*args)
        except SystemExit:
            return True
        return False

    with tempfile.TemporaryDirectory() as t:
        d = Path(t)
        (d / 'opt').mkdir()
        exe_path = d / 'opt' / 'trial'
        exe_path.write_bytes(b'binary one')
        row = d / 'cell.result'
        exe = identity(d, [exe_path])
        checks = [
            (list(exe) == ['opt/trial'] and len(exe['opt/trial']) == 64, 'digest keyed by relative path'),
            (reuse(row, exe) is False, 'absent row is computed'),
        ]
        row.write_text(json.dumps(dict(key='k', arm='b', exe=exe)) + '\n')
        checks.append((reuse(row, exe) is True, 'row from the same binary is reused'))
        exe_path.write_bytes(b'binary two, rebuilt')
        os.utime(exe_path, ns=(1, 1))
        later = identity(d, [exe_path])
        checks.append((later != exe and refused(reuse, row, later), 'row from another binary is refused'))
        row.write_text(json.dumps(dict(key='k', arm='b')) + '\n')
        checks.append((refused(reuse, row, later), 'row without digests is refused'))
        checks.append((refused(bound, d, dict(key='k', arm='b', exe=exe)), 'collect refuses a stale row'))
        checks.append((refused(bound, d, dict(key='k', arm='b')), 'collect refuses a row without digests'))
        bound(d, dict(key='k', arm='b', exe=later))
        checks.append((True, 'collect accepts a row bound to the present binary'))
    for ok, label in checks:
        print('ok  ' if ok else 'FAIL', label)
    if not all(ok for ok, _ in checks):
        raise SystemExit('identity self-test failed')
    print('identity self-test passed')


if __name__ == '__main__':
    import sys
    if sys.argv[1:] != ['--self-test']:
        raise SystemExit('usage: identity.py --self-test')
    self_test()
