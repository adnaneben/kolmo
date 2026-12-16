"""Independent scalar reads of E4h1 and IC. No wrapping, fallback or timing.

These are deliberately different implementations from the C decoders.
The caller must enforce its own total output cap and outer integrity check.
"""
# SPDX-License-Identifier: Apache-2.0
from zlib import crc32


def check(ok):
    if not ok:
        raise ValueError("invalid primitive body")


class Bytes:
    def __init__(self, buf):
        self.buf = memoryview(buf)
        self.p = 0

    def left(self):
        return len(self.buf) - self.p

    def take(self, n):
        check(0 <= n <= self.left())
        self.p += n
        return self.buf[self.p - n:self.p]

    def integer(self, n=1):
        return int.from_bytes(self.take(n), "little")


class Stream:
    """Independent codebook and bounded MSB-first bit input."""
    def __init__(self, src, alphabet):
        desc = src.integer(3)
        self.s = Bytes(src.take(desc >> 2))
        self.bits = self.value = 0
        self.k = alphabet
        self.kind = kind = desc & 3
        if kind == 0:
            self.width = (alphabet - 1).bit_length()
        elif kind == 1:
            self.one = self.s.integer()
            check(self.one < alphabet)
        else:
            if kind == 2:
                order = [(length, symbol)
                         for j, b in enumerate(self.s.take(alphabet // 2))
                         for length, symbol in ((b >> 4, 2*j), (b & 15, 2*j+1))
                         if length]
            else:
                order = []
                last = -1
                for _ in range(self.s.integer()):
                    sym, length = self.s.take(2)
                    check(last < sym < alphabet and 1 <= length <= 15)
                    order.append((length, sym))
                    last = sym
            # Canonical prefix tree as occupied subintervals of [0,2^15).
            self.codes = {}
            pos = 0
            for length, symbol in sorted(order):
                block = 1 << (15-length)
                check(pos + block <= 32768 and pos % block == 0)
                self.codes[(1 << length) | (pos // block)] = symbol
                pos += block
            check(pos == 32768)

    def read(self, width):
        while self.bits < width:
            self.value = self.value * 256 + self.s.integer()
            self.bits += 8
        self.bits -= width
        result, self.value = divmod(self.value, 1 << self.bits)
        return result

    def symbol(self):
        if self.kind == 0:
            v = self.read(self.width)
            check(v < self.k)
            return v
        if self.kind == 1:
            return self.one
        code = 1
        for _ in range(15):
            code = 2*code + self.read(1)
            if code in self.codes:
                return self.codes[code]
        raise ValueError("bad prefix")

    def done(self):
        check(self.s.left() == 0 and self.bits < 8 and self.value == 0)


def pair(body, n):
    """Decode a complete E4h1 body from the 4H wire specification."""
    check(18 < n <= 2**28 and 8 <= len(body) < n)
    src = Bytes(body)
    check(src.take(4) == b"E4h1" and src.integer(4) == n)
    out = bytearray()
    while len(out) < n:
        start = src.p
        size = min(n-len(out), 65536)
        stop = len(out) + size
        mode = src.integer()
        if mode == 4:
            out.extend(src.take(size))
            continue
        check(mode < 4)
        runs, distances, literals = [Stream(src, k) for k in (42, 30, 256)]
        check(src.p-start < size)
        offsets = [1, 4]
        while len(out) < stop:
            copy, index = divmod(runs.symbol(), 21)
            size = index if index < 8 else (1 << (index-5)) + runs.read(index-5)
            size += 1 + copy
            check(size <= stop-len(out))
            if copy:
                k = distances.symbol()
                if k < 2:
                    distance = offsets[k]
                else:
                    distance = (1 << (k-2)) + distances.read(k-2)
                    check(distance not in offsets)
                check(distance <= len(out))
                if distance != offsets[0]:
                    offsets = [distance, offsets[0]]
                # Overlap induces a periodic suffix. Copy from an immutable seed.
                pat = out[-distance:][:size] if distance <= size else out[len(out)-distance:len(out)-distance+size]
                count, tail = divmod(size, len(pat))
                out.extend(pat * count)
                out.extend(pat[:tail])
            else:
                lag = (0, offsets[0], 1, 4)[mode]
                for _ in range(size):
                    base = out[-lag] if 0 < lag <= len(out) else 0
                    out.append((base + literals.symbol()) & 255)
        for stream in (runs, distances, literals):
            stream.done()
    check(src.left() == 0 and len(out) == n)
    return bytes(out)


def number(src):
    value = 0
    for i in range(3):
        b = src.integer()
        value |= (b & 127) << (7*i)
        if b < 128:
            check(i == 0 or b > 0)
            return value
    raise ValueError("invalid gap/count")


def sparse(body, n):
    """Decode an IC packet from the mode and field description supplied by C."""
    check(12 <= len(body) < n <= 2**21)
    src = Bytes(body)
    check(src.take(2) == b"IC" and src.integer(3) == n)
    stride = src.integer()
    check(1 <= stride <= min(32, n))
    expected = src.integer(4)
    out = bytearray(n)
    for j in range(stride):
        length = len(range(j, n, stride))
        mode = src.integer()
        check(mode <= 5)
        if mode == 0:
            out[j::stride] = src.take(length)
            continue
        seed = src.integer()
        if mode == 1:
            out[j::stride] = bytes((seed,)) * length
            continue
        predicts = mode >= 4
        if predicts:
            check(length >= 2)
            step = src.integer()
            out[j] = seed
        span = length - predicts
        residual = bytearray(span)
        if mode & 1:
            count = number(src)
            check(count < span)
            cursor = 0
            for _ in range(count):
                cursor += number(src)
                check(cursor < span)
                residual[cursor] = src.integer()
                check(residual[cursor] != 0)
                cursor += 1
        else:
            flags = src.take((span+7)//8)
            count = 0
            for byte, mask in enumerate(flags):
                while mask:
                    bit = mask & -mask
                    index = 8*byte + bit.bit_length() - 1
                    check(index < span)
                    residual[index] = src.integer()
                    check(residual[index] != 0)
                    mask -= bit
                    count += 1
            check(count < span)
        pos = j + stride*predicts
        if predicts:
            for err in residual:
                out[pos] = (out[pos-stride] + step + err) & 255
                pos += stride
        else:
            out[pos::stride] = bytes((seed + delta) & 255 for delta in residual)
    check(not src.left() and crc32(out) == expected)
    return bytes(out)
