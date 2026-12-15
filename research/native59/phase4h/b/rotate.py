"""Doubled-suffix oracle on small blocks and periodic long checks. Apache-2.0."""
import ctypes as c
import csv
from hashlib import sha256
from itertools import product
import struct
import sys
from array import array

lib = c.CDLL(sys.argv[1])
rows = csv.writer(sys.stdout, lineterminator="\n")
rows.writerow("kind size cases overrides rejected input_sha256 stage_sha256 restored_sha256".split())


def oracle(unit, h):
    n = len(unit)
    # Check the true doubled suffix order when the input is small.
    if h == 1:
        return sorted(range(n), key=lambda j: (unit+unit)[j:])
    # For the long cases unit has unique bytes, so the first byte suffices.
    assert len(set(unit)) == n
    return [j + n*t for j in sorted(range(n), key=lambda i:unit[i])
            for t in reversed(range(h))]


def restore(col, primary):
    # Stable first-column order, no expected period or stopping row supplied.
    next_row = sorted(range(len(col)), key=col.__getitem__)
    out = bytearray()
    for _ in col:
        primary = next_row[primary]
        out.append(col[primary])
    return bytes(out)


def group(tag, size, cases):
    original, stage, restored = sha256(), sha256(), sha256()
    count = overrides = invalid = 0
    for unit, h in cases:
        raw = unit*h
        n = len(raw)
        order = oracle(unit, h)
        col = bytes(raw[j-1] for j in order)
        primary = order.index(0)
        actual = c.create_string_buffer(n)
        starts = (c.c_uint32 * n)()
        p = c.c_uint32()
        assert lib.h4b_rotate(raw, n, n, actual, starts, c.byref(p))
        invalid += 1
        flags = [0xFFFFFFFF]
        if h == 1:
            flags += [i for i, j in enumerate(order)
                      if j and raw[j:] + raw[:j] == raw]
        elif h > 1:
            flags.append(primary+1-h)
        for flag in flags:
            assert not lib.h4b_rotate(raw, n, flag, actual, starts, c.byref(p))
            assert p.value == (primary if flag == 0xFFFFFFFF else flag)
            assert list(starts) == order and actual.raw == col
            decoded = restore(actual.raw, p.value)
            assert raw == decoded
            original.update(raw)
            restored.update(decoded)
            stage.update(struct.pack("<II", n, p.value))
            stage.update(actual.raw)
            words = array("I", starts)
            if sys.byteorder != "little":
                words.byteswap()
            stage.update(words.tobytes())
            overrides += flag != 0xFFFFFFFF
        count += 1
    rows.writerow([tag,size,count,overrides,invalid,original.hexdigest(),stage.hexdigest(),
                   restored.hexdigest()])


for n in range(1,11):
    group("binary",n,((bytes(x),1) for x in product((0,1), repeat=n)))
for level in (1, 5, 9):
    period = bytes((j*23+49)%256 for j in range(53))
    copies = (level*100000 - 19)//len(period)
    group("periodic",len(period)*copies,[(period,copies)])
