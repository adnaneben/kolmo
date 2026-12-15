# SPDX-License-Identifier: Apache-2.0
"""Exact E4h1 payload oracle, restricted to the verified ladder domain."""
from collections import Counter
from heapq import heapify, heappop, heappush
from itertools import combinations


def table(symbols, alphabet, extras=0):
    """Independent Huffman mass identity. Here ≤64 occurrences imply depth <16."""
    plain = (len(symbols)*(alphabet-1).bit_length() + extras + 7)//8
    mass = list(Counter(symbols).values())
    if len(mass) <= 1:
        return min(plain, 1+(extras+7)//8)
    header = min(alphabet//2, 1+2*len(mass))
    heapify(mass)
    total = extras
    while len(mass) > 1:
        parent = heappop(mass) + heappop(mass)
        total += parent
        heappush(mass, parent)
    return min(plain, header+(total+7)//8)


def refit(raw, copies):
    n = len(raw)
    a, b, pos = 1, 4, 0
    distances = []
    literal = [[] for _ in range(4)]
    spans = []
    for j, d in copies + ((n, 0),):
        if j > pos:
            spans.append(j-pos)
        for i in range(pos, j):
            for mode, stride in enumerate((0, a, 1, 4)):
                prediction = raw[i-stride] if 0 < stride <= i else 0
                literal[mode].append((raw[i]-prediction) & 255)
        if d:
            distances.append(0 if d == a else 1 if d == b else 1+d.bit_length())
            if d != a:
                a, b = d, a
            pos = j+2

    # With no copies, n length-one literal runs allow a singleton table.
    # With copies, mixed run symbols force ≥6 B if Huffman coded. The
    # unsplit fixed-width cost is ≤6 B and any split adds ≥1 net bit.
    runs = 1
    if copies:
        extras = sum(0 if length <= 8 else (length-1).bit_length()-1
                     for length in spans)
        runs = (6*(len(copies)+len(spans)) + extras + 7)//8
        assert 1 <= runs <= 6 and spans
    dist = table(distances, 30, sum(max(k-2, 0) for k in distances))
    lit, mode = min((table(row, 256), i) for i, row in enumerate(literal))
    return dict(copies=copies, spans=spans, mode=mode, runs=runs,
                distance=dist, literal=lit, payload=18+runs+dist+lit)


def exact(raw, k):
    n = len(raw)
    assert 19 <= n <= 64 and 0 <= k <= 2
    pairs = [(i, d) for i in range(1, n-1) for d in range(1, i+1)
             if raw[i:i+2] == raw[i-d:i-d+2]]
    assert len(pairs) == k
    assert all(i+2 == n or raw[i+2] != raw[i-d+2] for i, d in pairs)
    assert all(y[0] >= x[0]+2 for x, y in zip(pairs, pairs[1:]))
    trials = [refit(raw, sub) for t in range(k+1) for sub in combinations(pairs, t)]
    best = min(x["payload"] for x in trials)
    return dict(legal_sets=trials, minimum=best, charged=min(n, best))
