"""Untimed deterministic development tests only. Apache-2.0."""
from collections import Counter
from itertools import groupby
from hashlib import sha256
from math import log2
from pathlib import Path
import csv
import ctypes as c
import sys
import ref

home = Path(sys.argv[1])
lib = c.CDLL(str(home / "study.so"))
writer = csv.writer(sys.stdout, lineterminator="\n")


def digest(x):
    return sha256(x).hexdigest()


def generate(n, seed=0x4B179):
    out = bytearray()
    for _ in range(n):
        seed ^= (seed << 13) & 0xFFFFFFFF
        seed ^= seed >> 17
        seed ^= (seed << 5) & 0xFFFFFFFF
        out.append(seed & 255)
    return bytes(out)


def families():
    r = generate(65537)
    yield "zero", bytes(1024)
    yield "tie", (r[:23] * 101)
    yield "sparse", bytes(x % 3 * 124 for x in r[:16385])
    yield "skew", bytes(x if x < 21 else 122 for x in r[:16384])
    yield "copy", r[:4099] * 3 + r[4099:4721]
    yield "drift", bytes(x >> (7 - (j // 2048)) for j, x in enumerate(r[:16384]))
    yield "break", bytes(x % 5 for x in r[:8192]) + r[8192:16384]
    yield "runs", b"".join(bytes([x % 17]) * (1 + x//5) for x in r[:682])
    yield "record", b"".join(
        f"map/{x % 19:02d} total={j:04d} next={x:03d} status={x % 3}\n".encode()
        for j, x in enumerate(r[:1200]))
    yield "uniform", r[:16384]
    yield "wide", bytes(x % 211 for x in r[:24576])
    yield "bands", bytes((x & 31) | ((j//24 % 7) << 5) for j, x in enumerate(r))


def compact(x):
    b = c.create_string_buffer(len(x))
    primary = lib.sorted(x, len(x), b)
    assert ref.inverse(b.raw, [primary]) == x
    return b.raw, primary


def h0(sequence):
    freqs = Counter(sequence)
    size = sum(freqs.values())
    return size * log2(size) - sum(k*log2(k) for k in freqs.values())


def h1(x):
    return h0(zip(x, x[1:])) - h0(x[:-1])


def trial():
    writer.writerow("family arm n raw_h0_bits raw_h1_bits bwt_h1_bits runs single "
                    "runs_2_3 runs_4_7 runs_ge8 spans local trial0 trial1 overflow0 "
                    "overflow1 last_boundary rank_B new_B length_B bits_coded "
                    "partial0 partial1 magic_tag_B primary_B mode_B final_B "
                    "logloss_bits first1024_bits status payload_or_raw_B "
                    "raw_sha256 payload_or_raw_sha256 restored_sha256".split())
    for name, raw in families():
        n = len(raw)
        col, _ = compact(raw)
        runs = [sum(1 for _ in g) for _, g in groupby(col)]
        bucket = Counter(min(3, k.bit_length()-1) for k in runs)
        prefix = [n, round(h0(raw), 3), round(h1(raw), 3), round(h1(col), 3),
                  len(runs), *(bucket[i] for i in range(4))]
        dst, out = (c.create_string_buffer(n) for _ in range(2))
        for arm in (-1, 0, 1):
            a, loss = (c.c_size_t * 14)(), (c.c_double * 2)()
            z = lib.study(raw, n, dst, arm, a, loss)
            stream = dst.raw[:z]
            if arm < 0:
                size = lib.h4b_enc(raw, n, out, n)
                assert size == z and out.raw[:size] == stream
            if z:
                assert z == 7 + 5*a[0] + sum(a[7:10])
                assert not lib.h4b_dec(stream, z, out, n)
                restored = ref.decode(stream, n)
                assert restored == raw == out.raw
                actual = [4,3,a[0],4*a[0],*(round(v, 3) for v in loss),"accept"]
            else:
                restored = stream = raw
                actual = [0,0,0,0,"","","decline_raw"]
            writer.writerow([name,("shared","local","best")[arm], *prefix,
                             *a[:13], *actual, len(stream), digest(raw),
                             digest(stream), digest(restored)])


def partition(cost, marks):
    best = {0:(0, [])}
    for j in marks[1:]:
        best[j] = min((best[i][0]+cost[i][j-1], best[i][1]+[j])
                      for i in best)
    return best[marks[-1]]


def split():
    writer.writerow("case grid raw_n runs h0_ideal_gain_bits "
                    "extra_header_B loss_vs_opt_B uncut_minus_wire_B "
                    "cuts wire_B raw_sha256 wire_sha256 restored_sha256".split())
    r = generate(256)
    cases = [r[:112], b"ananas" * 27, bytes(x % 3 for x in r),
             r[:80] + bytes(120), bytes(x % 5 for x in r[:99]) + r[99:],
             bytes(x % 2 if i < 50 else x % 31 for i, x in enumerate(r)),
             b"".join(bytes([x % 7]) * (x % 15+1) for x in r[:182])[:256],
             b"".join(f"key/{v % 3}:val/{v % 7}\n".encode() for v in r[:60])[:256]]
    for case, x in enumerate(cases):
        if len(sys.argv) > 3 and case < int(sys.argv[3]):
            continue
        n = len(x)
        col, primary = compact(x)
        ends = [0]
        for _, group in groupby(col):
            ends.append(ends[-1] + len(list(group)))
        m = len(ends)-1
        assert 1 <= m <= 256
        cost = []
        tmp = c.create_string_buffer(n*64+7)
        row = (c.c_uint32 * m)()
        for begin in range(m):
            lib.segment(col, n, begin, m, row, tmp)
            cost.append(row[:])
        exact, _ = partition(cost, list(range(m+1)))
        for step in (1, 8, 256):
            stored, cuts = partition(cost, list(range(0,m,step))+[m])
            stream = b"HBX" + primary.to_bytes(3, "little")
            base = 0
            for end in cuts:
                z = lib.segment(col, n, base, end, row, tmp)
                stream += tmp.raw[:z]
                base = end
            assert len(stream) == 6 + stored
            decoded, used = ref.expand(stream, 6, n, explicit=True)
            restored = ref.inverse(decoded, [int.from_bytes(stream[3:6], "little")])
            assert used == len(stream) and restored == x
            ideal = max((h0(col)-h0(col[:p])-h0(col[p:]) for p in ends[1:-1]),
                        default=0)
            writer.writerow([case, step, n, m, round(ideal,3), 7*(len(cuts)-1),
                             stored-exact, cost[0][-1]-stored, "+".join(map(str,cuts)),
                             len(stream), digest(x), digest(stream), digest(restored)])


if __name__ == "__main__":
    {"split":split, "trial":trial}[sys.argv[2]]()
