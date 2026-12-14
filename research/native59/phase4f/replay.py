#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Untimed T1 byte oracle. The selector library sees only bytes and length."""
import csv
import ctypes as C
import hashlib
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[2]
BASE = '8e2d15029a09eebb9060f473a774c944774304c8'
FIXTURES = ROOT / 'tests/v12/r0.0.2/in'
K = 1024
M = K * K
REASONS = ['short', 'diffuse', 'text', 'smooth', 'shift', 'fallback']
STRENGTH = ['low', 'medium', 'high']
FIELDS = ['reason', 'confidence', 'sample', 'probes', 'live', 'plain', 'letters',
          'spaces', 'punctuation', 'zeros', 'energy', 'recurring', 'equal',
          'distance', 'delta_sq', 'mean_sq', 'drift']


def background():
    # macOS sandbox can deny setpriority even for nice +19. Lower this
    # thread's scheduling class and require that background QoS took effect.
    if sys.platform == 'darwin':
        darwin = C.CDLL(None)
        if darwin.pthread_set_qos_class_self_np(9, 0) or darwin.qos_class_self() != 9:
            raise SystemExit('cannot set background QoS')
    elif os.getpriority(os.PRIO_PROCESS, 0) != 19:
        raise SystemExit('launch with nice -n 19')


def idle():
    logs = list(Path.home().glob('Kolmo-Reviews/review-*/evidence/quiet-window.log'))
    if sys.platform == 'darwin' and not logs:
        raise SystemExit('quiet-window.log not found')
    for log in logs:
        active = set()
        for line in log.read_text().splitlines():
            fields = line.split()
            if len(fields) >= 3:
                if fields[1] == 'start':
                    active.add(fields[2])
                if fields[1] == 'end':
                    active.discard(fields[2])
        if active:
            raise SystemExit(f'quiet window active {active}')


class Plan(C.Structure):
    _fields_ = [('arm', C.c_int)] + [(name, C.c_uint) for name in FIELDS]


def library():
    idle()
    build = HERE / 'build'
    build.mkdir(exist_ok=True)
    src = ROOT / 'src'
    test = ROOT / 'tests/independence'
    b4 = HERE.parent / 'phase4b'
    so = build / 'oracle.so'
    subprocess.run(['cc', '-std=c11', '-O2', '-Wall', '-Wextra', '-Werror',
                    '-fPIC', '-shared', '-pthread', '-I', src, '-I', test, HERE / 'route.c',
                    b4 / 'frame.c', b4 / 'inverse.c', b4 / 'sort.c', src / 'algo/par.c',
                    src / 'algo/krans.c', test / 'inputs.c', '-o', so], check=True)
    lib = C.CDLL(str(so))
    ptr, size, integer = C.c_void_p, C.c_size_t, C.c_int
    for name, result, args in [
            ('indep_make_input', ptr, [C.c_char_p, C.POINTER(integer)]),
            ('b4_bound', size, [size]),
            ('b4_pack', size, [ptr, size, ptr, size, integer, integer]),
            ('b4_unpack', integer, [ptr, size, ptr, size, integer]),
            ('f4_select', integer, [ptr, size, integer]),
            ('f4_plan', Plan, [ptr, size, integer])]:
        fn = getattr(lib, name)
        fn.restype, fn.argtypes = result, args
    return lib


def noise(key, n):
    return hashlib.shake_256(key.encode('ascii')).digest(n)


def series(key, n, period, jitter):
    return bytes((i//period + v % jitter) % 256
                 for i, v in enumerate(noise(key, n)))


def corpus(lib, split):
    if split == 'fit':
        free = C.CDLL(None).free
        free.argtypes, free.restype = [C.c_void_p], None
        with (HERE.parent / 'phase4b/evidence/final.csv').open() as f:
            for row in csv.DictReader(f):
                panel, name = row['panel'], row['name']
                if panel == 'archive':
                    data = subprocess.check_output(['git', 'archive', '--format=tar',
                                                    BASE, 'src'], cwd=ROOT)
                elif panel == 'synthetic':
                    n = C.c_int()
                    ptr = lib.indep_make_input(name.encode(), C.byref(n))
                    assert ptr
                    data = C.string_at(ptr, n.value)
                    free(ptr)
                else:
                    data = (ROOT / name).read_bytes()
                assert len(data) == int(row['n'])
                yield panel, name, data
        yield 'controls', 'noise', noise('fit', 128*K)
        yield 'controls', 'repeat', noise('repeat', 65537) * 3
        yield 'controls', 'ramp', bytes(range(256)) * 512
        yield 'controls', 'stair', series('stair', 128*K, 5, 13)
        yield 'controls', 'drift', noise('head', M) + bytes(M)
        yield 'controls', 'step', noise('step', M).translate(bytes(v//8 for v in range(256))) + noise('tail', M)
        yield 'controls', 'tiny', b'hello'
        yield 'controls', 'offset', noise('twins', 87779) * 2 + noise('trailer', 7100)
        yield 'controls', 'copy3', (noise('a', 8192) + noise('b', 91179)) * 3 + bytes(45)
        yield 'controls', 'partial', noise('whole', 393216) + noise('whole', 197971)
        yield 'controls', 'smallcopy', noise('fragment', 31771) * 2 + noise('post', 3029)
        yield 'controls', 'blank', bytes(65536)
        yield 'controls', 'mean', bytes(40 + ((i // 50 + v % 15) % 150)
                                        for i, v in enumerate(noise('mean', 96*K)))
    elif split == 'transfer':
        for name in ('service.log', 'minified.json', 'genome.fa', 'tone.wav', 'records.bin',
                     'photo.pgm', 'clip.y4m', 'values.f64', 'table.csv', 'random.bin'):
            yield 'fixtures', name, (FIXTURES / name).read_bytes()
        yield 'generated', 'unaligned', noise('base', 74317) * 3 + noise('tail2', 5099)
        yield 'generated', 'quadrants', noise('quarter', 31709) * 4
        yield 'generated', 'literal', noise('transfer', 511*K)
        yield 'generated', 'ripple', series('ripple', 189*K, 11, 21)
        yield 'generated', 'stripes', bytes((i//97 + i//419) & 255 for i in range(117*K))
        yield 'generated', 'plateaus', b''.join(bytes([v]) * (v + 13) for v in noise('plateau', 1491))
        yield 'generated', 'samples', b''.join((i*i).to_bytes(8, 'little') for i in range(32000))
        yield 'generated', 'hybrid', noise('start', M) + series('tail3', M//2, 8, 7)
        yield 'generated', 'empty', b''
        yield 'fixtures', 'rgb.ppm.L9.kolmo', (FIXTURES.parent / 'rgb.ppm.L9.kolmo').read_bytes()
    else:
        raise SystemExit('use fit or transfer')


def sha(x):
    return hashlib.sha256(x).hexdigest()


def measure(lib, split, panel, name, data):
    n = len(data)
    src = C.create_string_buffer(data)
    digest = sha(data)
    # Decision first. No oracle result or score exists yet.
    p = lib.f4_plan(src, n, 0)
    alt = lib.f4_plan(src, n, 1)
    assert lib.f4_select(src, n, 0) == p.arm and -1 <= p.arm <= 5
    assert lib.f4_select(src, n, 1) == alt.arm and alt.arm in (6, p.arm)
    assert p.sample <= 4096 and p.probes <= 1024
    out = dict(split=split, panel=panel, case=name, n=n, sha256=digest, arm=p.arm,
               if_model=alt.arm, model_conf=STRENGTH[alt.confidence])
    out.update({f: getattr(p, f) for f in FIELDS})
    out.update(reason=REASONS[p.reason], confidence=STRENGTH[p.confidence])
    cap = lib.b4_bound(n)
    frame = C.create_string_buffer(cap)
    decoded = C.create_string_buffer(n+1)
    lengths = []
    for a in range(6):
        idle()
        z = lib.b4_pack(src, n, frame, cap, a, 1)
        assert 0 < z <= cap
        C.memset(decoded, 173, n+1)
        assert not lib.b4_unpack(frame, z, decoded, n, 1)
        restored = decoded.raw[:n]
        assert sha(restored) == digest and restored == data and decoded.raw[n] == 173
        lengths.append(z)
        out[f'b{a}'] = z
        out[f'h{a}'] = sha(frame.raw[:z])
    assert src.raw[:n] == data
    baseline = min(n, lengths[4])
    selected = n if p.arm == -1 else lengths[p.arm]
    price = min(n, selected)
    oracle = min(n, *lengths)
    out.update(frame=selected, price=price, baseline=baseline, delta=price-baseline,
               oracle=oracle, best=([-1] + list(range(6)))[[n, *lengths].index(oracle)],
               regret=price-oracle, verified=6)
    return out


def main():
    if not __debug__:
        raise SystemExit('requires Python assertions')
    background()
    split, = sys.argv[1:]
    lib = library()
    w = None
    for panel, name, data in corpus(lib, split):
        row = measure(lib, split, panel, name, data)
        if w is None:
            w = csv.DictWriter(sys.stdout, fieldnames=list(row), lineterminator='\n')
            w.writeheader()
        w.writerow(row)
        sys.stdout.flush()


if __name__ == '__main__':
    main()
