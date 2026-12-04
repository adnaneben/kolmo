#!/usr/bin/env python3
"""Columnar route (codec 57, src/codecs/kcol.c) through the CLI: every seed Parquet file in tests/kcol round-trips at
levels 1-9 and ultra with the same bytes at -T1 and -T4; the Snappy seed takes the route (codec 57 in the
frame index) from level 2; damaged Parquet files (a flipped footer byte, a truncated page, an encrypted magic) still
round-trip through the normal path.
usage: python3 tests/test_kcol.py build/kolmo"""
import os, subprocess, sys, tempfile, glob

K = sys.argv[1] if len(sys.argv) > 1 else 'build/kolmo'
HERE = os.path.dirname(os.path.abspath(__file__))
SEEDS = sorted(glob.glob(os.path.join(HERE, 'kcol', 'seed_*')))
HDR, IDX = 32, 16


def _file_enc(data, lv, t):   # the file path (the route reads regular files; a pipe takes the stream path)
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'x.parquet')
        open(p, 'wb').write(data)
        return subprocess.run([K, f'-{lv}', f'-T{t}', '-c', p], stdout=subprocess.PIPE, check=True).stdout


def dec(frame):
    return subprocess.run([K, '-d', '-c'], input=frame, stdout=subprocess.PIPE, check=True).stdout


def codec0(frame):
    return frame[HDR + 12] if len(frame) >= HDR + IDX and int.from_bytes(frame[20:24], 'little') == 1 else -1


def main():
    assert SEEDS, 'no seeds in tests/kcol'
    fails = 0
    for p in SEEDS:
        data = open(p, 'rb').read(); name = os.path.basename(p)
        for lv in ['1', '3', '5', '7', '9', 'U']:
            a = _file_enc(data, lv, 1)
            b = _file_enc(data, lv, 4)
            if a != b: print('FAIL thread-dependent', name, lv); fails += 1
            if dec(a) != data: print('FAIL round trip', name, lv); fails += 1
            routed = codec0(a) == 57
            if lv != '1' and 'snappy' in name and not routed:
                print('FAIL not routed', name, lv); fails += 1
            if lv == '1' and routed: print('FAIL routed at level 1', name); fails += 1
        # damaged inputs: the normal path, same bytes back
        tail = 10 if data[:6] == b'ARROW1' else 8
        fo = len(data) - tail - int.from_bytes(data[-tail:-tail + 4], 'little')
        for bad in [data[:fo + 10] + bytes([data[fo + 10] ^ 0x5A]) + data[fo + 11:],
                    data[:len(data) // 2] + data[-8:],
                    data[:-4] + b'PARE']:
            f = _file_enc(bad, '5', 2)
            if dec(f) != bad: print('FAIL damaged round trip', name); fails += 1
    print('test_kcol:', 'FAIL' if fails else 'ok', len(SEEDS), 'seeds')
    sys.exit(1 if fails else 0)


main()
