"""Independent scalar reader and fixture writer, from the private TC wire contract."""
# SPDX-License-Identifier: Apache-2.0
from collections import defaultdict

class Invalid(ValueError):
    pass

def require(ok, cause):
    if not ok:
        raise Invalid(cause)

class Partition:
    """Intervals [base, end), exact integer weights. Wire=None regenerates fixtures."""
    def __init__(self, wire=None):
        self.base, self.end = 0, 1 << 32
        self.source, self.out = wire, bytearray()
        self.point = int.from_bytes(wire[1:5], "big") if wire is not None else 0
        self.pos = 5
        self.counts = defaultdict(lambda: [0, 0])

    def ask(self, key, want=None, local=None):
        base, end = self.base, self.end
        g = self.counts[key]
        num, den = g[0]+1, 2+sum(g)
        counters = [g]
        if local is not None:
            pair = self.counts[local]
            num, den = pair[0]*den+4*num, (sum(pair)+4)*den
            counters.append(pair)
        at = base + max(1, min(end-base-1, (end-base)*num // den))
        if self.source is None:
            require(want in (0, 1), "missing symbol")
            bit = int(want)
        else:
            require(base <= self.point < end, "outside")
            bit = int(self.point >= at)
        if bit:
            base = at
        else:
            end = at
        for pair in counters:
            pair[bit] += 1
            if sum(pair) >= 1024:
                pair[:] = [(c+1)//2 for c in pair]
        while (base >> 24) == ((end-1) >> 24):
            page = base >> 24
            if self.source is None:
                self.out.append(page)
            else:
                require(self.pos < len(self.source), "short")
                self.point = self.point % (1<<24)*256 + self.source[self.pos]
                self.pos += 1
            base = (base - page*(1<<24))*256
            end = (end - page*(1<<24))*256
        self.base, self.end = base, end
        return bit

def _visit(n, runs, wire=None, known=None):
    state = Partition(wire)
    out, positions = bytearray(), {}
    last_was_run = False

    def key():
        u,v,w = out[-3:]
        return (v-u) % 256, (w-v) % 256

    def put(octet):
        if len(out) >= 3:
            positions[key()] = len(out)
        out.append(octet)

    while len(out) < n:
        i = len(out)
        j = positions.get(key()) if i >= 3 else None
        hit = j is not None
        shift = (out[-1]-out[j-1]) % 256 if hit else 0
        move = bool(shift)
        m = 0
        if known is not None and runs and hit:
            while m < min(n-i,65535) and (known[j+m]+shift) % 256 == known[i+m]:
                m += 1
        if runs and hit:
            last_was_run = bool(state.ask(("flag", last_was_run, move, i-j <= 16), m>0))
        else:
            last_was_run = False
        if last_was_run:
            depth = 0
            while state.ask(("prefix", move, depth), (m >> depth) > 1):
                depth += 1
                require(depth <= 15, "length prefix")
            length = 1
            for step in range(depth):
                ref = (m >> (depth-step-1)) & 1
                length = 2*length + state.ask(("low", depth, step), ref)
            require(i + length <= n, "overshoot")
            for r in range(length):
                put((out[j+r]+shift) % 256)
        else:
            prediction = (out[j]+shift) % 256 if hit else 0
            residual = (known[i]^prediction) if known is not None else 0
            context = out[-1] if i else 0
            node = 1
            for b in reversed(range(8)):
                bit = state.ask(("g", hit, node), (residual >> b) & 1, ("l", hit, context, node))
                node = 2*node + bit
            put((node-256) ^ prediction)
    if known is not None:
        require(out == known, "fixture")
        return bytes([208 + runs]) + bytes(state.out) + state.base.to_bytes(4, "big")
    require(state.pos == len(wire), "suffix")
    require(state.point == state.base, "trailer")
    return bytes(out)

def read(wire, n):
    require(type(n) is int and 1 <= n <= 2**24, "n")
    require(len(wire) >= 5 and wire[0] in (208,209), "tag/length")
    return _visit(n, wire[0] == 209, wire=wire)

def fixture(raw, mode):
    require(mode in (0,1) and 1 <= len(raw) <= 2**24, "fixture input")
    return _visit(len(raw), bool(mode), known=raw)
