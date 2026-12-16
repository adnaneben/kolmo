# SPDX-License-Identifier: Apache-2.0
"""Handwritten IC bodies independent of the encoder, including correct-CRC negatives."""
import ctypes as ct
import sys
from binascii import crc32

from panel import library
from ref import decode


def vectors():
    def packet(raw, lane_bytes, width=1):
        return (b"IC" + len(raw).to_bytes(3, "little") + bytes([width]) +
                crc32(raw).to_bytes(4, "little") + lane_bytes)

    a = b"A" * 41
    b = b"B" + a[1:-1] + b"C"
    slope = bytes((65 - i * 7) % 256 for i in range(len(a)))
    const = packet(a, b"\1A")
    yield "constant", const, a
    yield "odd tail", packet(b, b"\0" + b[::2] + b"\1A", 2), b
    yield "map ends", packet(b, b"\2A\1\0\0\0\0\1\1\2"), b
    yield "gap ends", packet(b, b"\3A\2\0\1\x27\2"), b
    yield "predict map", packet(slope, b"\4A\xf9" + bytes(5)), slope
    yield "predict gaps", packet(slope, b"\5A\xf9\0"), slope
    yield "wrong signature", b"Z" + const[1:], None
    yield "wrong size", const[:2] + b"\x28" + const[3:], None
    yield "wrong CRC", const[:-1] + b"S", None
    yield "empty stride", packet(a, b"\1A", 0), None
    yield "excess stride", packet(a, b"\1A", 33), None
    yield "bad tag", packet(a, b"\6A"), None
    yield "short map", packet(a, b"\2A" + bytes(5)), None
    yield "dirty padding", packet(a, b"\2A" + bytes(5) + b"\2"), None
    yield "zero residual", packet(a, b"\2A\1" + bytes(6)), None
    yield "zero gap residual", packet(a, b"\3A\1\0\0"), None
    yield "zero step residual", packet(slope, b"\5A\xf9\1\0\0"), None
    yield "redundant count", packet(a, b"\3A\x80\0"), None
    yield "redundant skip", packet(b, b"\3A\2\x80\0\1\x27\2"), None
    yield "long count", packet(a, b"\3A\x80\x80\x80\0"), None
    yield "past end", packet(a, b"\3A\1\x29\1"), None
    yield "past step", packet(a, b"\5A\0\1\x28\1"), None
    yield "missing residual", packet(a, b"\3A\1\0"), None
    yield "no mode hit", packet(a, b"\2@\xff\xff\x1f" + bytes([1]) * 21 + b"\1A", 2), None
    yield "trailing", const + b"\0", None
    yield "truncated", const[:-1], None


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("enable assertions")
    libs = [library(path) for path in sys.argv[1:]]
    assert len(libs) == 2
    accepted = rejected = 0
    for name, body, raw in vectors():
        try:
            result = decode(body, 41)
        except ValueError:
            result = None
        assert result == raw, name
        for lib in libs:
            guard = bytes([0xf3]) * 42
            dst = ct.create_string_buffer(guard, len(guard))
            fail = lib.i4c_dec(body, len(body), dst, 41)
            assert bool(fail) == (raw is None), name
            assert dst.raw == (guard if fail else raw + guard[-1:]), name
        accepted += raw is not None
        rejected += raw is None
    print(f"handwritten bodies, both C builds and Python: accepted={accepted} rejected={rejected}")
