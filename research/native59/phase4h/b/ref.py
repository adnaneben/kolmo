"""Independent scalar HB1 reader. Apache-2.0. Caller authenticates raw length."""
from array import array

STRIDE = 262144
CHUNK = 4194304


def require(ok):
    if not ok:
        raise ValueError("invalid HB1 payload")


def inverse(col, marks):
    """Build Psi in first-column order. Follow it forwards from the primary."""
    n = len(col)
    totals = [0] * 256
    for c in col:
        totals[c] += 1
    starts = [1]
    for count in totals:
        starts.append(starts[-1] + count)
    psi = array("I", [0]) * (n + 1)
    for offset, c in enumerate(col):
        row = offset + int(offset >= marks[0])
        psi[starts[c]] = row
        starts[c] += 1
    out = bytearray()
    row = marks[0]
    for i in range(n):
        require(row != 0)
        if not i % STRIDE:
            require(row == marks[i // STRIDE])
        row = psi[row]
        out.append(col[row - (row > marks[0])])
    require(row == 0)
    return out


class Interval:
    """Use distance above the left endpoint and inclusive width."""
    def __init__(self, payload, offset):
        self.data = payload
        require(offset + 4 <= len(payload))
        self.dist = int.from_bytes(payload[offset:offset+4], "big")
        self.width = 2**32
        self.base = 0
        self.at = offset + 4

    def take(self, p):
        mass = 1 + (self.width - 1) * max(1, p) // 4096
        event = self.dist >= mass
        if event:
            self.dist -= mass
            self.base += mass
            self.width -= mass
        else:
            self.width = mass
        while self.base // 2**24 == (self.base + self.width - 1) // 2**24:
            require(self.at < len(self.data))
            self.dist = 256 * self.dist + self.data[self.at]
            self.width *= 256
            self.base = (self.base % 2**24) * 256
            self.at += 1
        return event


def update(counters, bit):
    counters[bit] += 1
    if counters[bit] == 128:
        counters[0] //= 2
        counters[1] //= 2


def magnitude(top, read):
    width = 0
    while 1 << (width+1) <= top and read(width):
        width += 1
    prefix = 1
    for i in reversed(range(width)):
        id_ = 24 + (1 << width) + prefix if width < 7 else 152 + i
        prefix *= 2
        if prefix < top >> i:
            prefix += read(id_)
    return prefix, min(width, 7)


def expand(src, start, n, *, explicit=False):
    estimates = {}
    last = {}
    table = []
    result = bytearray()
    at = start
    a = b = ra = rb = 0

    def read(node):
        p = 2048
        cache = []
        for key, weight in keys:
            pair = estimates.setdefault((key, node), [0, 0])
            p = (pair[0]*4096 + weight*p) // (pair[0]+pair[1]+weight)
            cache.append(pair)
        if local:
            pair = new.setdefault((axis, node), [0, 0])
            p = (pair[0]*4096 + 12*p) // (pair[0]+pair[1]+12)
            cache.append(pair)
        bit = buff.take(p)
        for pair in cache:
            update(pair, bit)
        return bit

    while len(result) < n:
        limit = 4096
        if explicit:
            limit = int.from_bytes(src[at:at+2], "little")
            require(0 < limit <= 256)
            at += 2
        require(at < len(src) and src[at] in (0, 1))
        local, new = src[at], {}
        buff = Interval(src, at+1)
        for counter in range(limit):
            axis = "rank"
            keys = (("r", 1), (("r1", a, b), 12), (("r2", ra//8, rb//8), 20))
            if table:
                rank, a = magnitude(min(255, len(table)), read)
            else:
                rank = 0
            if rank < len(table):
                value = table.pop(rank)
            else:
                value = sum(read(176+i) << i for i in reversed(range(8)))
                require(value not in table)
            table.insert(0, value)
            axis = "length"
            keys = (("l", 1), (("l1", b, a), 12),
                    (("l2", last.get(value, 0), rb//8), 20))
            repeat, b = magnitude(n - len(result), read)
            last[value] = b
            ra += a - ra//8
            rb += b - rb//8
            result.extend(bytes([value]) * repeat)
            if len(result) == n:
                require(not explicit or counter + 1 == limit)
                break
        require(buff.dist == 0)
        at = buff.at
    return result, at


def decode(src: bytes, n: int) -> bytes:
    require(12 <= len(src) < n <= 2**27 and src[:3] == b"HB1")
    at, raw = 3, bytearray()
    while len(raw) < n:
        size = min(n-len(raw), CHUNK)
        require(at < len(src))
        mode = src[at]
        at += 1
        if mode == 0:
            require(at + size <= len(src))
            raw.extend(src[at:at+size])
            at += size
            continue
        require(mode == 1)
        begin = at
        samples = []
        for _ in range(0, size, STRIDE):
            sample = int.from_bytes(src[at:at+3], "little")
            require(1 <= sample <= size)
            at += 3
            samples.append(sample)
        block, at = expand(src, at, size)
        require(at - begin < size)
        raw.extend(inverse(block, samples))
    require(at == len(src))
    return bytes(raw)
