"""H4C1 scalar reader. Python integers, CDF search and sparse prediction maps."""
from bisect import bisect_right


def require(condition):
    if not condition:
        raise ValueError('invalid H4C1 payload')


def decode(src: bytes, n: int) -> bytes:
    require(0 < n <= 2**28 and len(src) <= 4*n+1024)
    cursor = 0

    def read(k=1):
        nonlocal cursor
        part = src[cursor:cursor+k]
        require(len(part) == k)
        cursor += k
        return int.from_bytes(part, 'little')

    require(read(4) == int.from_bytes(b'H4C1', 'little'))
    precision, lanes = read(), read()
    require(10 <= precision <= 14 and lanes in (1, 2, 4, 8) and read(4) == n)
    scale = 1 << precision
    tables = []
    for alphabet in (21, 21, 21, 256):
        count = read(2)
        require(count <= alphabet)
        values, cuts = [], [0]
        for left in reversed(range(count)):
            sym = read()
            require(sym < alphabet and (not values or values[-1] < sym))
            values.append(sym)
            if left:
                amount = read()
                if amount >= 128:
                    high = read()
                    require(1 <= high < 128)
                    amount += (high - 1)*128
                require(0 < amount < scale - cuts[-1])
                cuts.append(cuts[-1]+amount)
        cuts.append(scale)
        tables.append((values, cuts))
    start = 2**23
    states = [read(4) for _ in range(lanes)]
    require(all(start <= s < 2**31 for s in states))

    def pop(table=None, size=0):
        quotient, digit = divmod(states[lane], (1 << size) if table is None else scale)
        if table is None:
            symbol, state = digit, quotient
        else:
            values, cuts = tables[table]
            require(values)
            k = bisect_right(cuts, digit)-1
            symbol = values[k]
            state = (cuts[k+1]-cuts[k])*quotient + digit-cuts[k]
        while state < start:
            state = 256*state + read()
        states[lane] = state
        return symbol

    # Derive keys from the output itself. Maps contain the latest successors.
    out = bytearray(8)
    maps = [{} for _ in range(4)]
    lane = context = last = 0
    while len(out)-8 < n:
        tag = pop(context)
        if tag >= 5:
            require(last in (0, 65535))
            last = length = 2**(tag-5) + pop(size=tag-5)
        else:
            last, length = 0, 1
        require(length <= n+8-len(out))
        for _ in range(length):
            tail = int.from_bytes(out[-8:], 'big')
            keys = ((tail * 11400714819323198485 >> 46) % 262144,
                    ((tail % 2**32) * 11400714819323198485 >> 47) % 131072,
                    tail % 65536, out[-1])
            guesses = [m.get(key, 0) for m, key in zip(maps, keys)] + [out[-1]]
            if tag:
                index = max(5-tag, 0)
                value = guesses[index]
                require(guesses.index(value) == index)
            else:
                value = pop(3)
                require(value not in guesses)
            for m, key in zip(maps, keys):
                m[key] = value
            out.append(value)
        lane = (lane+1) % lanes
        context = 2 if tag >= 5 else int(bool(tag))
    require(cursor == len(src) and states == [start]*lanes)
    return bytes(out[8:])
