#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""One selected encode per known stress case. Compare to frozen data afterwards."""
import csv
import ctypes as C
import subprocess
import sys
from replay import HERE, Plan, background, idle, library, sha
from stress import cases


def main():
    if not __debug__:
        raise SystemExit('requires Python assertions')
    background()
    lib = library()
    idle()
    so = HERE / 'build' / 'alternative.so'
    subprocess.run(['cc', '-std=c11', '-Wall', '-Wextra', '-Werror', '-O2',
                    '-fPIC', '-shared', HERE / 'route.c', HERE / 'safe.c',
                    '-o', so], check=True)
    safe = C.CDLL(str(so)).f4_safe_plan
    safe.argtypes, safe.restype = [C.c_void_p, C.c_size_t, C.c_int], Plan
    with (HERE / 'evidence' / 'stress.csv').open() as src:
        frozen = list(csv.DictReader(src))
    rows = []
    for name, data in cases():
        idle()
        n = len(data)
        raw = C.create_string_buffer(data)
        p = safe(raw, n, 0)
        assert 0 <= p.arm < 6 and p.arm == safe(raw, n, 1).arm
        old = lib.f4_plan(raw, n, 0)
        for key, _ in Plan._fields_:
            if key not in ('arm', 'confidence'):
                assert getattr(p, key) == getattr(old, key)
        if old.arm == -1:
            assert old.reason == 1 and p.arm == 4 and p.confidence == 0
        else:
            assert (p.arm, p.confidence) == (old.arm, old.confidence)
        cap = lib.b4_bound(n)
        frame, dec = C.create_string_buffer(cap), C.create_string_buffer(n)
        z = lib.b4_pack(raw, n, frame, cap, p.arm, 1)
        assert 0 < z <= cap and not lib.b4_unpack(frame, z, dec, n, 1)
        assert raw.raw[:n] == data == dec.raw and sha(dec.raw) == sha(data)
        prior = frozen[len(rows)]
        assert name == prior['case'] and sha(data) == prior['sha256']
        assert old.arm == int(prior['arm']) and z == int(prior[f'b{p.arm}'])
        digest = sha(frame.raw[:z])
        assert digest == prior[f'h{p.arm}']
        rows.append(dict(case=name, n=n, sha256=sha(data), v1_arm=old.arm,
                         v1_price=prior['price'], arm=p.arm, frame=z, price=min(n, z),
                         delta=min(n, z)-int(prior['price']), oracle=prior['oracle'],
                         regret=min(n, z)-int(prior['oracle']), encoded_sha256=digest,
                         verified=1))
    assert len(rows) == len(frozen)
    writer = csv.DictWriter(sys.stdout, fieldnames=list(rows[0]), lineterminator='\n')
    writer.writeheader()
    writer.writerows(rows)


if __name__ == '__main__':
    main()
