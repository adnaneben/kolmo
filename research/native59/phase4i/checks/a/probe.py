"""Clock-free effective-settings smoke. One control only, no transfer or fit bytes."""
# SPDX-License-Identifier: Apache-2.0
import bz2
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parents[2] / 'phase4h' / 'a'))
import control
from build import PINS

ENV = {k:v for k,v in os.environ.items() if not k.startswith('KOLMO_')}
SEED = b'Kolmo/4I/checks/a/capabilities/v1'


def witness():
    codes = hashlib.shake_256(SEED).digest(4600)
    bins = 'small oval broad flat vacant heavy lined sealed spare amber green grey'.split()
    raw = b''.join(('cabinet %02d %s count %d\n' % (x%50, bins[y%12], y//8)).encode()
                   for x,y in zip(codes[::2],codes[1::2]))
    return bz2.compress(raw, 9)


def forms(arm, lv):
    base = '-' + ('U' if lv == 10 else str(lv))
    yield 'plain', [base], None, False
    yield 'suffix', [base+'e'], None, arm == 'M'
    yield 'environment', [base], '1', arm == 'M'
    yield 'long-extreme', [base,'--extreme'], None, arm == 'M'
    if arm == 'M':
        yield 'prefix', ['-e'+base[1:]], None, True
        yield 'separate', [base,'-e'], None, True
        yield 'long-rebuild', [base,'--rebuild'], None, True
        for arg in ('yes', '0', ''):
            yield 'env-'+arg, [base], arg, False


def invoke(exe, argv, data, env=None):
    r = subprocess.run([exe, *argv], input=data, env=env or ENV, capture_output=True)
    if r.returncode:
        raise ValueError((argv, r.returncode, r.stderr[:300]))
    return r.stdout, r.stderr


def run(root, lv):
    if lv not in range(1,11):
        raise ValueError(lv)
    b = witness()
    observations = []
    for arm in PINS:
        cli = root / arm / 'untimed'
        if (cli.parent/'.commit').read_text().strip() != PINS[arm]:
            raise ValueError(arm)
        api, params = {}, None
        for label, args, env, effective in forms(arm, lv):
            opts = ENV if env is None else dict(ENV, KOLMO_REBUILD=env)
            argv = args + ['-M','1G','-T1','-c','-']
            f, stderr = invoke(cli, argv, b, opts)
            y, _ = invoke(cli, ['-dc','-M','1G','-T1','-'], f)
            rows = re.findall(rb'^p4i: (\d+ -?\d+ (?:\d+ ){3}\d+)$', stderr, flags=re.M)
            if len(rows) != 1 or y != b:
                raise ValueError((arm, lv, label, 'parameters or cli round-trip', stderr[:160]))
            values = list(map(int, rows[0].split()))
            if params is None:
                params = values[:]
            expected = params[:]
            if effective:
                expected[4] |= 512
            if (values != expected or bool(values[4] & 512) != effective
                    or values[2] != 1 or values[5] != 1 << 30):
                raise ValueError((arm, lv, label, 'effective settings'))
            if effective not in api:
                frame, restored, info = control.run(root,arm,b,lv,1,rebuild=effective)
                if frame is None or restored != b or len(frame) > len(api.get(False,(frame,))[0]):
                    raise ValueError((arm, lv, label, 'stock or rebuild growth'))
                api[effective] = frame, info
            frame, info = api[effective]
            if frame != f:
                raise ValueError((arm,lv,label,'CLI/API drift'))
            observations.append(dict(
                system=arm, level=lv, spelling=label, argv=argv, environment=env,
                rebuild_available=arm=='M', effective_rebuild=effective, params=values,
                n=len(b), source=control.digest(b), wire=control.digest(f), size=len(f),
                restored=control.digest(y), route=info['route'], declared=info['declared'],
                api_clean_trace=True, readers=info['readers']))
    return observations


if __name__ == '__main__':
    d = Path(sys.argv[1])
    level = int(sys.argv[2])
    p = d / ('alias-%02d.jsonl' % level)
    with p.open('x') as f:
        for row in run(d,level):
            print(json.dumps(row, sort_keys=True, separators=(',',':')), file=f)
    print(p.name)
