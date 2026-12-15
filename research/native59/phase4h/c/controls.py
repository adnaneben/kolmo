"""Matched static arithmetic and canonical Huffman controls for frozen H4C1 events."""
from collections import Counter
from heapq import heapify, heappop, heappush
from math import log2

from ref import require


def model(wire):
    """Parse H4C1 sparse CDFs as symbol -> (lower endpoint, width)."""
    j, scale = 10, 2**wire[4]
    rows = []
    for width in (21, 21, 21, 256):
        count = int.from_bytes(wire[j:j+2], 'little')
        j += 2
        require(count <= width)
        row, a = {}, 0
        for i in range(count):
            v = wire[j]
            j += 1
            require(v < width and (not row or v > max(row)))
            f = scale-a
            if i+1 < count:
                f = wire[j]
                j += 1
                if f >= 128:
                    require(0 < wire[j] < 128)
                    f += 128*(wire[j]-1)
                    j += 1
                require(0 < f < scale-a)
            row[v] = a, f
            a += f
        rows.append(row)
    return rows, j


def lift(events):
    """Independent event -> byte expansion for the matched controls."""
    out = bytearray()
    hist = 0
    seen = {}
    for tag, arg in events:
        count = (1 << (tag-5))+arg if tag >= 5 else 1
        for _ in range(count):
            a = (hist*11400714819323198485 % 2**64) // 2**46
            b = ((hist & 0xffffffff)*11400714819323198485 % 2**64) // 2**47
            keys = [hist & 255, hist & 65535, b, a]
            v = arg if not tag else (hist & 255 if tag == 1 else
                    seen.get((min(tag, 5)-2, keys[min(tag, 5)-2]), 0))
            out.append(v)
            for idx, key in enumerate(keys):
                seen[idx, key] = v
            hist = (hist*256 + v) % 2**64
    return bytes(out)


def transitions(events, pooled=False):
    prev = 0
    for tag, arg in events:
        yield (0 if pooled else prev), tag
        if tag == 0:
            yield 3, arg
        if tag > 5:
            yield 5-tag, arg
        prev = min(2, int(tag > 0) + int(tag >= 5))


def from_frozen(wire, events):
    """Derive the C entropy stream solely from the frozen events and CDFs."""
    rows, j = model(wire)
    precision, lanes = wire[4:6]
    state = [2**23] * lanes
    data = bytearray()

    def add(symbol, table=None, bits=precision):
        a, f = (symbol, 1) if table is None else rows[table][symbol]
        while state[lane] * 2**bits >= (2**31) * f:
            state[lane], octet = divmod(state[lane], 256)
            data.append(octet)
        quotient, remainder = divmod(state[lane], f)
        state[lane] = quotient * 2**bits + a + remainder

    for i in reversed(range(len(events))):
        lane = i % lanes
        tag, arg = events[i]
        preceding = events[i-1][0] if i else 0
        if not tag:
            add(arg, 3)
        elif tag > 5:
            add(arg, bits=tag-5)
        add(tag, 2 if preceding >= 5 else int(bool(preceding)))
    return wire[:j] + b''.join(s.to_bytes(4, 'little') for s in state) + data[::-1]


def price(events, rows, scale, pooled=False):
    """Return ideal costs, including fixed bypass bits. Last field prices a
    frozen first-half fit on the second half with add-half over the full alphabet."""
    seq = list(transitions(events, pooled))
    sub = 0
    train, test = seq[:len(seq)//2], seq[len(seq)//2:]
    counts, totals = Counter(seq), Counter(c for c, v in seq)
    half, marginal = Counter(train), Counter(c for c, v in train)
    ideal = quantized = 0.
    for (c, s), count in counts.items():
        if c >= 0:
            ideal -= count*log2(count/totals[c])
            quantized -= count*log2(rows[c][s][1]/scale)
        else:
            sub -= c*count
    held = sum(-c if c < 0 else log2((marginal[c]+(128 if c == 3 else 10.5)) /
                                      (half[c, s]+0.5)) for c, s in test)
    return len(seq), sub, round(ideal+sub, 3), round(quantized+sub, 3), round(held, 3)


def canonical(row):
    # Each merge increases the depth of every member by one. Resolve equal
    # weights by lexicographic order of the subtree's ordered symbols.
    heap = [(f, (v,)) for v, (_, f) in row.items()]
    heapify(heap)
    lengths = Counter({v: 0 for v in row})
    while len(heap) > 1:
        a, left = heappop(heap)
        b, right = heappop(heap)
        lengths.update(left+right)
        heappush(heap, (a+b, left+right))
    words = {}
    next_word = previous = 0
    for d, s in sorted((d, s) for s, d in lengths.items()):
        next_word <<= d-previous
        words[s] = format(next_word, f'0{d}b') if d else ''
        next_word += 1
        previous = d
    return words


FULL = 1 << 32
HALF = FULL//2
Q = HALF//2


def shift(lo, hi):
    if hi <= HALF:
        return 0
    if lo >= HALF:
        return HALF
    if lo >= Q and hi <= 3*Q:
        return Q
    return None


def interval(lo, hi, start, count, total):
    span = hi-lo
    return lo + span*start//total, lo + span*(start+count)//total


def write(events, header, form, arithmetic):
    header = (b'H4A1' if arithmetic else b'H4H1') + bytes((12, form)) + header[6:]
    rows, j = model(header)
    require(j == len(header))
    words = list(map(canonical, rows)) if not arithmetic else None
    data = []
    lo, hi, pending = 0, FULL, 0
    for c, v in transitions(events, form == 1):
        if not arithmetic:
            data.append(words[c][v] if c >= 0 else format(v, f'0{-c}b'))
            continue
        a, f, total = (*rows[c][v], 4096) if c >= 0 else (v, 1, 1 << -c)
        lo, hi = interval(lo, hi, a, f, total)
        while (bias := shift(lo, hi)) is not None:
            if bias == Q:
                pending += 1
            else:
                data.append(('1'+'0'*pending) if bias else ('0'+'1'*pending))
                pending = 0
            lo, hi = 2*(lo-bias), 2*(hi-bias)
    if arithmetic:
        terminal = format(lo, '032b')
        data.append(terminal[0] + str(1-int(terminal[0]))*pending + terminal[1:])
    bits = ''.join(data)
    padding = -len(bits) % 8
    body = bits + '0'*padding
    return header + int(body or '0', 2).to_bytes(len(body)//8, 'big'), padding


def read(wire):
    require(wire[:4] in (b'H4A1', b'H4H1') and wire[4] == 12 and wire[5] < 3)
    n = int.from_bytes(wire[6:10], 'little')
    require(0 < n < 2**17)
    rows, j = model(wire)
    arith = wire[:4] == b'H4A1'
    stream = ''.join(format(b, '08b') for b in wire[j:])
    pos = 0
    lo, hi = 0, FULL

    def bits(d):
        nonlocal pos
        pos += d
        require(pos <= len(stream))
        return stream[pos-d:pos]

    if arith:
        value = int(bits(32), 2)
        lookup = [[s for s, (_, amount) in row.items() for _ in range(amount)] for row in rows]
    else:
        codes = [{word: v for v, word in canonical(row).items()} for row in rows]

    def get(c):
        nonlocal lo, hi, value
        if not arith:
            if c < 0:
                return int(bits(-c), 2)
            word = ''
            while word not in codes[c]:
                require(len(word) < 255)
                word += bits(1)
            return codes[c][word]
        total = 4096 if c >= 0 else 1 << -c
        require(lo <= value < hi)
        slot = ((value-lo+1)*total-1)//(hi-lo)
        if c >= 0:
            require(lookup[c])
            v = lookup[c][slot]
            a, f = rows[c][v]
        else:
            a, f, v = slot, 1, slot
        lo, hi = interval(lo, hi, a, f, total)
        while (bias := shift(lo, hi)) is not None:
            lo, hi = 2*(lo-bias), 2*(hi-bias)
            value = 2*(value-bias) + int(bits(1))
        return v

    prev = 0
    events = []
    while n:
        tag = get(0 if wire[5] == 1 else prev)
        require(wire[5] != 2 or tag <= 5)
        arg = get(3) if tag == 0 else (get(5-tag) if tag > 5 else 0)
        events.append((tag, arg))
        prev = 2 if tag >= 5 else int(bool(tag))
        n -= (1 << (tag-5))+arg if tag >= 5 else 1
        require(n >= 0)
    require((not arith or value == lo) and len(stream)-pos < 8 and '1' not in stream[pos:])
    return events, lift(events)
