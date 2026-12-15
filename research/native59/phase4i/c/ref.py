# SPDX-License-Identifier: Apache-2.0
"""Independent scalar IC reader. Walk rows in order, predicting on demand."""
from binascii import crc32
from io import BytesIO

TAGS = ("raw", "constant", "value-map", "value-gaps", "step-map", "step-gaps")


def inspect_body(src: bytes, n: int):
    if not (12 <= len(src) < n <= 2**21 and src[:2] == b"IC"
            and int.from_bytes(src[2:5], "little") == n):
        raise ValueError("IC length or signature")
    width = src[5]
    if not 1 <= width <= min(n, 32):
        raise ValueError("stride")
    stream = BytesIO(src)
    stream.seek(10)

    def take(k=1):
        data = stream.read(k)
        if len(data) != k:
            raise ValueError("short body")
        return data

    def integer():
        value = 0
        for k, scale in enumerate((1, 128, 16384)):
            b = take()[0]
            value += (b % 128) * scale
            if b < 128:
                if k and b == 0:
                    raise ValueError("redundant group")
                return value
        raise ValueError("long integer")

    def exceptions(tag, m):
        if tag in (2, 4):
            bits = take((m + 7) // 8)
            if int.from_bytes(bits, "little") >> m:
                raise ValueError("bitmap padding")
            for i in range(m):
                if bits[i // 8] & (1 << (i % 8)):
                    yield i, take()[0]
        else:
            pos = -1
            for _ in range(integer()):
                pos += 1 + integer()
                if pos >= m:
                    raise ValueError("gap past column")
                yield pos, take()[0]

    decoded = bytearray(n)
    info = []
    for col in range(width):
        start = stream.tell()
        size = len(range(col, n, width))
        tag = take()[0]
        if tag >= len(TAGS):
            raise ValueError("unknown mode")
        k = 0
        if tag == 0:
            lane = take(size)
        elif tag == 1:
            lane = take() * size
        else:
            seed = take()[0]
            predicted = tag in (4, 5)
            lane = bytearray([seed] if predicted else [])
            step = take()[0] if predicted else 0
            count = size - len(lane)
            updates = exceptions(tag, count)
            event = next(updates, None)
            for i in range(count):
                estimate = lane[-1] + step if predicted else seed
                if event and event[0] == i:
                    if not event[1]:
                        raise ValueError("zero innovation")
                    estimate += event[1]
                    k += 1
                    event = next(updates, None)
                lane.append(estimate % 256)
            if event or k >= count:
                raise ValueError("too many exceptions")
        decoded[col::width] = lane
        info.append((TAGS[tag], stream.tell() - start, k))
    if stream.read(1) or crc32(decoded) != int.from_bytes(src[6:10], "little"):
        raise ValueError("trailing data or CRC")
    return bytes(decoded), info


def decode(src: bytes, n: int) -> bytes:
    return inspect_body(src, n)[0]
