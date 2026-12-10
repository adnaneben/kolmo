#!/usr/bin/env python3
"""Columnar route (codec 57, src/codecs/kcol.c) through the CLI. The route is a rebuild route (the `e` suffix,
KOLMO_T_REBUILD; docs/ACCEPTANCE.md section 3c) and runs at ultra only, so for every seed file of tests/kcol:

  - without `e` no level writes codec 57, and with `e` no level but ultra does: -Ne gives -N's bytes at levels 1-9;
  - -Ue takes the route for the Snappy Parquet seeds and the uncompressed Arrow seed (codec 57 in the frame index),
    is smaller than -U there, gives the same bytes at -T1 and -T4, and round-trips; from standard input too;
  - -Ue gives -U's bytes for the seeds the footer gate declines (uncompressed, gzip Parquet; LZ4 Arrow);
  - memory: a routed frame declares a figure (header byte 11) and decodes under a limit at that figure; under an
    explicit limit (-M) the frame written declares at most the limit and decodes under the same limit, and under a
    limit at ultra's floor, where the layout's frame cannot be coded beside the route's buffers, -Ue gives -U's bytes;
  - a routed frame whose declared figure is lowered below what its buffers need is refused, not decoded;
  - damaged Parquet files (a flipped footer byte, a truncated page, an encrypted magic) round-trip.
usage: python3 tests/test_kcol.py build/kolmo"""
import glob, os, subprocess, sys, tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from format_reference import crc32c   # noqa: E402  (the header CRC, FORMAT.md 2.1)

K = sys.argv[1] if len(sys.argv) > 1 else 'build/kolmo'
HERE = os.path.dirname(os.path.abspath(__file__))
SEEDS = sorted(glob.glob(os.path.join(HERE, 'kcol', 'seed_*')))
ROUTED = ('seed_snappy.parquet', 'seed_v2.parquet', 'seed_mixed.parquet', 'seed_arrow.feather')   # make_seeds.py: what the footer gate takes
HDR, IDX, MIB = 32, 16, 1 << 20
ENV = {k: v for k, v in os.environ.items() if k not in ('KOLMO_MEMLIMIT', 'KOLMO_REBUILD')}
STEPS = [1048576, 1143481, 1246975, 1359835, 1482911, 1617126, 1763488, 1923097]
fails = 0


def bad(*what):
    global fails
    fails += 1
    print('FAIL', *what)


def enc(data, flags, stdin=False):   # a regular file (the usual path), or standard input
    if stdin:
        return subprocess.run([K, *flags, '-c', '-'], input=data, stdout=subprocess.PIPE, env=ENV, check=True).stdout
    with tempfile.TemporaryDirectory() as d:
        p = os.path.join(d, 'x.parquet')
        open(p, 'wb').write(data)
        return subprocess.run([K, *flags, '-c', p], stdout=subprocess.PIPE, env=ENV, check=True).stdout


def dec(frame, flags=()):
    r = subprocess.run([K, '-d', '-c', *flags], input=frame, stdout=subprocess.PIPE, stderr=subprocess.PIPE, env=ENV)
    return r.stdout if r.returncode == 0 else None


def codec0(frame):
    return frame[HDR + 12] if len(frame) >= HDR + IDX and int.from_bytes(frame[20:24], 'little') == 1 else -1


def declared(v):   # header byte 11 (SPEC.md, Decode working set)
    return STEPS[v & 7] << (v >> 3) if v else 0


def main():
    if not SEEDS:
        sys.exit('no seeds in tests/kcol')
    routed_n = 0
    for p in SEEDS:
        data = open(p, 'rb').read(); name = os.path.basename(p)
        plain = {}
        for lv in ['1', '3', '5', '9', 'U']:
            a = plain[lv] = enc(data, [f'-{lv}', '-T1'])
            if codec0(a) == 57: bad('codec 57 without e', name, lv)
            if lv != 'U' and enc(data, [f'-{lv}e', '-T1']) != a: bad(f'-{lv}e differs from -{lv}', name)
        a = enc(data, ['-Ue', '-T1'])
        if enc(data, ['-Ue', '-T4']) != a: bad('thread-dependent', name)
        if dec(a) != data: bad('round trip', name)
        if len(a) > len(plain['U']): bad('-Ue larger than -U', name, len(a), len(plain['U']))
        if name not in ROUTED:
            if a != plain['U']: bad('-Ue differs from -U on a file the gate declines', name)
            if enc(data, ['-Ue', '-T1', '-M', '300M']) != enc(data, ['-U', '-T1', '-M', '300M']): bad('-Ue -M differs from -U -M', name)
        else:
            routed_n += 1
            if codec0(a) != 57 or len(a) >= len(plain['U']): bad('not routed', name, codec0(a), len(a), len(plain['U']))
            b = enc(data, ['-Ue', '-T1'], stdin=True)
            if dec(b) != data or len(b) > len(plain['U']): bad('standard input', name)
            # the declared figure: decodes at it, refused one byte under it
            need = declared(a[11])
            if not need: bad('no declared figure', name)
            if dec(a, ['-M', str(need)]) != data: bad('does not decode under its declared figure', name, need)
            if dec(a, ['-M', str(need - 1)]) is not None: bad('decodes under less than its declared figure', name)
            # under an explicit limit: within it, and decodes under it
            for lim in (300, 400, 1100):
                m = enc(data, ['-Ue', '-T1', '-M', f'{lim}M'])
                if declared(m[11]) > lim * MIB: bad(f'-M {lim}M: declares', declared(m[11]), name)
                if dec(m, ['-M', f'{lim}M']) != data: bad(f'-M {lim}M: does not decode under the same limit', name)
                if len(m) > len(enc(data, ['-U', '-T1', '-M', f'{lim}M'])): bad(f'-Ue -M {lim}M larger than -U -M {lim}M', name)
                if lim == 300 and codec0(m) != 57: bad('-M 300M: not routed', name)
            if enc(data, ['-Ue', '-T1', '-M', '256M']) != enc(data, ['-U', '-T1', '-M', '256M']): bad('-M 256M (the floor): differs from -U', name)
            # a declared figure below the frame's own buffers (the nested frame's figure, the layout, twice the file):
            # corrupt, whatever the limit
            f = bytearray(a); f[11] = a[HDR + IDX + 4 + 11] - 1 if a[HDR + IDX + 4 + 11] > 1 else 1
            f[28:32] = crc32c(bytes(f[:28]) + bytes(f[HDR:HDR + IDX])).to_bytes(4, 'little')
            if dec(bytes(f)) is not None or dec(bytes(f), ['-M', 'max']) is not None: bad('a lowered declared figure decodes', name)
        # damaged inputs: the normal path, same bytes back
        tail = 10 if data[:6] == b'ARROW1' else 8
        fo = len(data) - tail - int.from_bytes(data[-tail:-tail + 4], 'little')
        for dm in [data[:fo + 10] + bytes([data[fo + 10] ^ 0x5A]) + data[fo + 11:],
                   data[:len(data) // 2] + data[-8:],
                   data[:-4] + b'PARE']:
            f = enc(dm, ['-Ue', '-T2'])
            if dec(f) != dm: bad('damaged round trip', name)
    if routed_n != len(ROUTED): bad('routed seeds', routed_n)
    print('test_kcol:', 'FAIL' if fails else 'ok', len(SEEDS), 'seeds,', routed_n, 'routed at -Ue')
    sys.exit(1 if fails else 0)


main()
