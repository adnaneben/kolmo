"""Strict stand-alone inverse of the private KPD2 frame, per lead's written spec."""
# SPDX-License-Identifier: Apache-2.0
import struct
import zlib

def check(ok, cause):
    if not ok:
        raise ValueError(cause)

def decode(frame, expected, level):
    check(28 <= len(frame) <= 2 * 2**20 + 4096, "wire bounds")
    magic, w, p, q, mode, n = struct.unpack_from("<4s4BI", frame)
    check(magic == b"KPD2" and mode == level and mode in (8, 9, 10), "frame kind")
    check(w in (2,4,8) and 1 <= q <= 8 and q <= p <= 64, "lags")
    check(4096 <= n <= 2**20 and n == expected and n % w == 0, "raw bounds")
    if mode==10:
        z, checksum = struct.unpack_from("<II", frame, 12)
    else:
        count, z, checksum = struct.unpack_from("<III", frame, 12)
    stop = len(frame) - 4
    check(z == len(frame) and zlib.crc32(frame[:stop]) == int.from_bytes(frame[-4:], "little"),
          "frame damage")
    pos = 20 if mode==10 else 24
    def fixed(size):
        nonlocal pos
        pos += size
        check(pos <= stop, "short field")
        return int.from_bytes(frame[pos-size:pos], "little")

    def variable(bits):
        """Shortest unsigned little-endian groups only."""
        value = 0
        for shift in range(0,bits,7):
            code = fixed(1)
            value |= (code & 127) << shift
            if code < 128:
                check((shift == 0 or code != 0) and value.bit_length() <= bits, "integer")
                return value
        raise ValueError("overflow")

    if mode==10:
        count = variable(32)
    check(n//w >= p+q and count <= n//w//128, "exceptions")

    def delta():
        code = variable(w*8)
        return (code >> 1) ^ -(code & 1)

    modulus = 1 << (8*w)
    # Keep only a circular p+q history and the staged result. The element
    # overwritten next is precisely the lower-left term x[i-p-q].
    history = [0]*(p+q)
    raw = bytearray()
    def push(i, x):
        x %= modulus
        history[i % (p+q)] = x
        raw.extend(x.to_bytes(w,"little"))

    for i in range(p+q):
        if level == 10 and i >= q:
            push(i, history[i-q]+delta())
        else:
            push(i, fixed(w))
    def changes():
        earliest = p+q
        for _ in range(count):
            index = fixed(4) if level == 8 else earliest + variable(32)
            check(earliest <= index < n//w, "position")
            correction = fixed(w) if level == 8 else delta()
            check(correction != 0, "zero exception")
            yield index, correction
            earliest = index+1
        check(pos == stop, "unconsumed")
        yield n//w, 0
    stream = changes()
    at, offset = next(stream)
    for i in range(p+q, n//w):
        x = history[i%(p+q)]
        x = history[(i+q)%(p+q)] + history[(i+p)%(p+q)] - x
        if i == at:
            x += offset
            at, offset = next(stream)
        push(i,x)
    check(at == n//w and len(raw) == n and zlib.crc32(raw) == checksum, "raw damage")
    return bytes(raw)

def reject_mutations(valid, n, level):
    def seal(b):
        return b + struct.pack("<I", zlib.crc32(b))

    def patch(at, replacement):
        body = bytearray(valid[:-4])
        body[at:at+len(replacement)] = replacement
        return seal(bytes(body))

    crc = 16 if level==10 else 20
    # At U the exception count is a varint. Replacing the first two bytes
    # by ff 7f already exceeds the largest permitted count of 4096.
    count = patch(20,b"\xff\x7f") if level==10 else patch(12,b"\xff"*4)
    malformed = {
        "cut": valid[:-1], "extra": valid + b"\0", "wrong width": patch(4,b"\x03"),
        "zero lag":patch(6,b"\0"), "claims 4GiB":patch(8,b"\xff"*4),
        "too many exceptions":count, "bad tag":patch(0,b"KPD0"),
        "same length wrong level":patch(7,b"\x07"),
        "bad raw checksum":patch(crc,bytes([valid[crc]^128])),
        "bad frame checksum": valid[:-1] + bytes([valid[-1]^1])
    }
    for case, bad in malformed.items():
        try:
            decode(bad,n,level)
        except ValueError:
            continue
        raise AssertionError(case)
    return len(malformed)
