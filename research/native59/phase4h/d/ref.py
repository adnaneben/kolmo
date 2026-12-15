# SPDX-License-Identifier: Apache-2.0
"""Standalone D reader using a sliding six-byte window and absolute bounds."""

MAX = 128 << 20
MOD = 1 << 48


class Interval:
    def __init__(self, wire):
        self.wire = wire
        self.window, self.base, self.size = 4, 0, MOD

    def relative(self):
        end = self.window + 6
        if end > len(self.wire):
            raise ValueError("missing arithmetic digits")
        code = int.from_bytes(self.wire[self.window:end], 'big')
        return (code - self.base) % MOD

    def read(self, masses):
        step = self.size // sum(masses)
        relative = self.relative()
        for symbol, mass in enumerate(masses):
            span = mass * step
            if relative < span:
                self.size = span
                while self.size < MOD // 256:
                    self.window += 1
                    self.base = (256 * self.base) % MOD
                    self.size *= 256
                self.base %= MOD
                return symbol
            relative -= span
            self.base += span
        raise ValueError("discarded interval suffix")


def update(row, symbol, limit):
    if sum(row) == limit:
        row[:] = [v // 2 for v in row]
    row[symbol] += 1


def combine(masses, counts):
    prior = 1 + len(counts) - counts.count(0)
    norm = sum(masses)
    return [a * prior + b * norm for a, b in zip(masses, counts)]


def decode(src: bytes, n: int) -> bytes:
    if not (10 <= len(src) < n <= MAX and int.from_bytes(src[:4], 'little') == n):
        raise ValueError("D length")
    stream = Interval(src)
    out = bytearray()
    addresses, flags, rows = {}, {}, {}
    run = 0
    for pos in range(n):
        prediction = None
        previous = out[-4:]
        if pos >= 4:
            slot = (int.from_bytes(previous, 'big') * 2654435761 >> 16) % 65536
            if run == 0:
                source = addresses.get(slot)
            addresses[slot] = pos
            if source is not None and out[source-4:source] == previous:
                prediction = out[source]
                bucket = min(7, run.bit_length()), out[-1] // 16
                pair = flags.setdefault(bucket, [0, 0])
                success = stream.read([2*c + 1 for c in pair])
                pair[success] += 1
                if pair[success] == 4096:
                    pair[:] = [v // 2 for v in pair]
                if success:
                    out.append(prediction)
                    source += 1
                    run += 1
                    continue
        run = 0
        suffix = int.from_bytes(previous[-2:], 'big')
        number = 0
        updates = []
        for depth in range(2):
            prefix = 0 if depth == 0 else 1 + number
            common = rows.setdefault(('base', prefix), [0]*16)
            one = rows.setdefault(('last', suffix % 256, prefix), [0]*16)
            address = ('second', ((17*suffix+prefix)*2654435761 >> 18) % 16384)
            tag, two = rows.get(address, (None, None))
            if tag != (suffix, prefix):
                two = [0]*16
            dist = combine(combine([1+2*c for c in common], one), two)
            if depth and prediction is not None and prediction // 16 == number:
                dist[prediction % 16] = 0
            symbol = stream.read(dist)
            number = 16*number + symbol
            updates.append((common, one, address, prefix, symbol))
        for common, one, address, prefix, symbol in updates:
            tag, two = rows.get(address, (None, None))
            if tag != (suffix, prefix):
                two = [0]*16
                rows[address] = ((suffix, prefix), two)
            for row, limit in [(common, 192), (one, 96), (two, 96)]:
                update(row, symbol, limit)
        out.append(number)
    if stream.window + 6 != len(src) or stream.relative():
        raise ValueError("noncanonical D termination")
    return bytes(out)
