"""Standalone scalar E4h1 decoder and additive bit ledger. No C dependencies."""
from collections import Counter


def check(condition):
    if not condition:
        raise ValueError("invalid E4h1 stream")


class Reader:
    def __init__(self, data):
        self.data = memoryview(data)
        self.cursor = 0

    def take(self, size):
        start = self.cursor
        self.cursor += size
        check(self.cursor <= len(self.data))
        return self.data[start:self.cursor]

    def number(self, size):
        return int.from_bytes(self.take(size), "little")


class Stream:
    def __init__(self, reader, alphabet, ledger):
        descriptor = reader.number(3)
        wire = Reader(reader.take(descriptor >> 2))
        mode = descriptor & 3
        self.width = None
        self.codes = {}
        self.alphabet = alphabet
        if mode == 0:
            self.width = (alphabet - 1).bit_length()
        elif mode == 1:
            value = wire.number(1)
            check(value < alphabet)
            self.codes[""] = value
        else:
            lengths = []
            if mode == 2:
                for pair in wire.take(alphabet // 2):
                    lengths.extend([pair >> 4, pair & 15])
            else:
                lengths = [0] * alphabet
                prev = -1
                for _ in range(wire.number(1)):
                    value, length = wire.take(2)
                    check(prev < value < alphabet and 1 <= length <= 15)
                    lengths[value] = length
                    prev = value
            # Allocate each symbol a consecutive interval in the unit
            # interval, using a common denominator of 32768.
            start = 0
            for length, value in sorted((l, v) for v, l in enumerate(lengths) if l):
                self.codes[format(start, "015b")[:length]] = value
                start += 1 << (15 - length)
            check(start == 32768)
        ledger["table"] += 8 * wire.cursor
        self.data = wire.data[wire.cursor:]
        self.bit = 0
        self.ledger = ledger

    def bits(self, size):
        if not size:
            return 0
        start = self.bit
        self.bit += size
        check(self.bit <= 8 * len(self.data))
        end = (self.bit + 7) // 8
        packed = int.from_bytes(self.data[start // 8:end], "big")
        return (packed >> (8 * end - self.bit)) & ((1 << size) - 1)

    def next(self):
        if self.width:
            x = self.bits(self.width)
            check(x < self.alphabet)
            return x
        prefix = ""
        while prefix not in self.codes:
            check(len(prefix) < 15)
            prefix += "1" if self.bits(1) else "0"
        return self.codes[prefix]

    def finish(self, key):
        unused = len(self.data) * 8 - self.bit
        self.ledger[key] += self.bit
        self.ledger["pad"] += unused
        check(unused < 8 and self.bits(unused) == 0)


def decode(src: bytes, n: int, ledger=None, events=None) -> bytes:
    check(18 < n <= 2**28 and 8 <= len(src) < n)
    f = Reader(src)
    check(f.take(4) == b"E4h1" and n == f.number(4))
    costs = Counter(frame=64)
    out = bytearray()
    for begin in range(0, n, 65536):
        limit = min(n, begin + 65536)
        pos = f.cursor
        mode = f.number(1)
        check(mode <= 4)
        costs["mode"] += 8
        if mode == 4:
            out.extend(f.take(limit - begin))
            costs["raw"] += 8 * (limit - begin)
            continue
        costs["boundary"] += 72
        op, dist, lit = [Stream(f, a, costs) for a in (42, 30, 256)]
        check(f.cursor - pos < limit - begin)
        recent = [1, 4]
        while len(out) < limit:
            copy, c = divmod(op.next(), 21)
            count = 1 + copy
            if c >= 8:
                count += 2**(c - 5) + op.bits(c - 5)
            else:
                count += c
            check(count <= limit - len(out))
            if copy:
                k = dist.next()
                if k < 2:
                    offset = recent[k]
                else:
                    offset = 2**(k - 2) + dist.bits(k - 2)
                    check(offset not in recent)
                check(offset <= len(out))
                if offset != recent[0]:
                    recent = [offset, recent[0]]
                if events is not None:
                    events.append((mode, count, offset, k))
                for _ in range(count):
                    out.append(out[-offset])
            else:
                stride = (0, recent[0], 1, 4)[mode]
                if events is not None:
                    events.append((mode, count, 0, -1))
                for _ in range(count):
                    prediction = out[-stride] if 0 < stride <= len(out) else 0
                    out.append((prediction + lit.next()) % 256)
        op.finish("run")
        dist.finish("distance")
        lit.finish("literal")
    check(f.cursor == len(src) and sum(costs.values()) == 8 * len(src))
    if ledger is not None:
        ledger.update(costs)
    return bytes(out)
