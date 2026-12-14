# SPDX-License-Identifier: Apache-2.0
"""Structural inventory of trusted fixtures. No decoding, checksums or input acceptance."""
from collections import Counter
import re


def require(condition):
    if not condition:
        raise ValueError("unexpected fixture structure")


class Reader:
    def __init__(self, data):
        self.rest = memoryview(data)

    def take(self, size):
        require(0 <= size <= len(self.rest))
        result, self.rest = self.rest[:size], self.rest[size:]
        return result

    def num(self, size=1):
        return int.from_bytes(self.take(size), "little")

    def uv(self):
        value = 0
        for i in range(10):
            octet = self.num()
            require(i < 9 or octet < 2)
            value |= (octet & 127) << (7 * i)
            if octet < 128:
                return value
        raise ValueError("invalid integer")


def leaves(r, where, counts):
    require(r.take(2) == b"G\x01")
    for _ in range(r.uv()):
        r.num()  # node operation
        for _ in range(r.uv()):
            r.uv()  # input stream
        r.uv()  # output stream
        r.take(r.uv())  # parameters
    for _ in range(r.uv()):
        r.uv()  # stream
        codec = r.num()
        r.uv()  # raw length
        leaf(Reader(r.take(r.uv())), codec, where + "leaf", counts)
    require(not r.rest)


def leaf(r, codec, where, counts):
    counts[where, codec] += 1
    if codec == 21:
        planes = r.num()
        require(2 <= planes <= 8)
        for _ in range(planes):
            sub = r.num()
            require(sub != 21)
            leaf(Reader(r.take(r.uv())), sub, where + "/plane", counts)
        require(not r.rest)
    elif codec == 23:
        r.uv()  # literal count
        for part in ("runs", "literals"):
            sub = r.num()
            require(sub not in (21, 23))
            if part == "runs":
                r.uv()  # raw length
            r.take(r.uv())
            counts[where + "/" + part, sub] += 1
        require(not r.rest)


NESTED = {20: "video", 53: "sqlite", 54: "font", 57: "columnar", 58: "rebuild"}


def frame(r, counts, where=""):
    header = r.take(32)
    require(header[:5] == b"CZN1\x0c")
    blocks = int.from_bytes(header[20:24], "little")
    index = Reader(r.take(16 * blocks))
    for _ in range(blocks):
        entry = index.take(16)
        payload = Reader(r.take(int.from_bytes(entry[4:8], "little")))
        codec, flag = entry[12], entry[13]
        counts[where + "block", codec] += 1
        payload.take(4)  # plan
        if codec in NESTED:
            require(not where and blocks == 1)
            name = "pdf" if codec == 20 and flag == 15 else NESTED[codec]
            n = 0
            while payload.rest:
                frame(payload, counts, name + "/")
                n += 1
            require(1 <= n <= (24 if codec == 54 else 1))
        elif codec == 12:
            leaves(payload, where, counts)
        elif flag == 13:
            payload.take(4)  # transformed length
            total = 0
            for _ in range(payload.num(2)):
                counts[where + "segment", payload.num()] += 1
                payload.take(4)
                total += payload.num(4)
                payload.take(4)
            require(total == len(payload.rest))


def member(r, counts):
    frame(r, counts)
    if not r.rest or r.rest[:4] in (b"CZNS", b"CZN1"):
        return
    size, number = len(r.rest), 0
    while r.rest[:4] != b"KEXT":
        r.take(4)
        r.take(r.num(8))
        r.take(4)
        number += 1
    size -= len(r.rest)
    require(r.take(8)[:5] == b"KEXT\x01")
    require(r.num(4) == number and r.num(8) == size)
    r.take(4)


def scan(data):
    r, counts = Reader(data), Counter()
    require(len(r.rest) > 0)
    while r.rest:
        if r.rest[:4] != b"CZNS":
            member(r, counts)
            continue
        require(r.take(12)[4] == 1)
        while True:
            length = r.num(8)
            if not length:
                break
            inner = Reader(r.take(length))
            member(inner, counts)
            require(not inner.rest)
    return counts


def legacy(data):
    # Versions 1 through 5 have one 16-byte index entry in these golden arrays.
    result = {}
    for key, body in re.findall(rb"legacy_v(\d+)\[\]\s*=\s*\{(.*?)\};", data, re.S):
        b = bytes(int(x, 16) for x in re.findall(rb"0x([0-9a-fA-F]{2})", body))
        require(b[:4] == b"CZN1" and b[4] == int(key))
        require(int.from_bytes(b[20:24], "little") == 1)
        require(int.from_bytes(b[36:40], "little") + 48 == len(b))
        result[int(key)] = (b[44], b[45])
    require(set(result) == set(range(1, 6)))
    return result
