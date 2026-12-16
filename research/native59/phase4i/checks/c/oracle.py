# SPDX-License-Identifier: Apache-2.0
"""Byte-optimal column proof for the IC grammar. No codec calls."""
from itertools import product
from collections import Counter
from itertools import groupby


def u(v):
    return 1 + int(v >= 128) + int(v >= 16384)


def alphabet(seq):
    """Exact bitmap and gap costs, excluding tag, seed and optional step."""
    counts = Counter(seq)
    surplus = Counter()
    total = 0
    for a, same in groupby(seq):
        run = sum(1 for _ in same)
        total += run
        if total < len(seq):
            surplus[a] += u(run)-1
    for a, freq in counts.items():
        k = len(seq)-freq
        yield a, k, k+(len(seq)+7)//8, 2*k+u(k)+surplus[a]


def best(seq, modal):
    choices = [(1+len(seq), 0, 0, 0)]
    if seq.count(seq[:1]) == len(seq):
        choices.append((2, 1, seq[0], 0))
    for step in (0, 1):
        if not step and not modal:
            continue
        symbols = seq if not step else bytes(
            (b-a)%256 for a,b in zip(seq, seq[1:]))
        fee = 2 + step
        for a, _, bitmap, gaps in alphabet(symbols):
            seed = a if not step else seq[0]
            d = a if step else 0
            choices.extend(((fee+bitmap, 2+2*step, seed, d),
                            (fee+gaps, 3+2*step, seed, d)))
    return min(choices)


def oracle(x, modal):
    opt = None
    for width in range(1, min(32,len(x))+1):
        columns = [best(x[j::width], modal) for j in range(width)]
        entry = (10 + sum(c[0] for c in columns), width, columns)
        opt = entry if opt is None else min(entry, opt)
    return opt


def bounds():
    """Compare histogram pricing to explicit enumeration of exception sites."""
    checked = 0
    for m in range(1, 13):
        for seq in product((0, 1), repeat=m):
            ranked = list(alphabet(seq))
            for a, k, bitmap, gap in ranked:
                pos = [i for i, b in enumerate(seq) if b != a]
                skips = [p-q-1 for p,q in zip(pos, [-1]+pos)]
                assert gap == k + u(k) + sum(map(u, skips))
                assert bitmap == k + (m+7)//8
            modal = min(ranked, key=lambda t:t[1::-1])
            assert min(modal[2:]) == min(min(t[2:]) for t in ranked)
            checked += 1
    return checked
