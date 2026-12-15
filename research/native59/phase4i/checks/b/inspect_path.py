# SPDX-License-Identifier: Apache-2.0
"""Analyze events after a separately verified scalar read. No search or writer changes."""
from collections import Counter
import ctypes as ct


class Edge(ct.Structure):
    _fields_ = [("d", ct.c_uint32), ("length", ct.c_uint32)]


def reprice(refit, raw, base, span, path, removed):
    edges = []
    for i, d, count in path:
        if i in removed:
            d = 0
        if not d and edges and not edges[-1].d:
            edges[-1].length += count
        else:
            edges.append(Edge(d, count))
    backwards = (Edge * len(edges))(*reversed(edges))
    cost = refit(raw, base, span, backwards, len(edges))
    assert cost
    return cost if cost < span else span+1


def evaluate(raw, wire, events, refit):
    # Two dependence views. The actual scalar byte loop reads offset d back.
    # A hypothetical period fill can instead index its pre-match seed.
    scalar, periodic = [0]*len(raw), [0]*len(raw)
    stats = Counter()
    epochs = []
    cursor = 8
    it = iter(events)
    replacement = 8
    for base in range(0, len(raw), 65536):
        stop = min(len(raw), base+65536)
        span = stop-base
        mode = wire[cursor]
        start = cursor
        cursor += 1
        if mode == 4:
            cursor += span
            epochs.append(dict(base=base, mode=mode, size=span+1))
            replacement += span+1
            continue
        for _ in range(3):
            size = int.from_bytes(wire[cursor:cursor+3], "little") >> 2
            cursor += 3+size
        billed = cursor-start
        path, eligible = [], {}
        i, a, b = base, 1, 4
        while i < stop:
            r, count, d, klass = next(it)
            assert r == mode and i+count <= stop
            path.append((i, d, count))
            if d:
                assert klass == (0 if d == a else 1 if d == b else d.bit_length()+1)
                stats["copies"] += 1
                stats["repeat"] += int(klass < 2)
                stats["pair"] += int(count == 2)
                stats["overlap"] += int(count > d)
                stats["across"] += int(i-d < base)
                for bound in (8, 128):
                    if count >= bound:
                        stats[f"long{bound}"] += 1
                        stats[f"bytes{bound}"] += count
                if count == 2 and klass >= 2 and (i+2 == stop or raw[i+2] != raw[i-d+2]):
                    eligible[i] = d
                    stats["new_pair"] += 1
                if d != a:
                    a, b = d, a
            stride = d or (0, a, 1, 4)[mode]
            for j in range(i, i+count):
                if 0 < stride <= j:
                    scalar[j] = 1+scalar[j-stride]
                    seed = i-d+(j-i)%d if d else j-stride
                    periodic[j] = 1+periodic[seed]
            i += count
        assert reprice(refit, raw, base, span, path, set()) == billed
        all_removed = billed
        samples = []
        if eligible:
            all_removed = reprice(refit, raw, base, span, path, eligible)
            keys = list(eligible)
            for i in sorted({keys[0], keys[len(keys)//2], keys[-1]}):
                counter = reprice(refit, raw, base, span, path, {i})
                total = min(len(raw), len(wire)+counter-billed)
                samples.append(dict(at=i, distance=eligible[i], changed_epoch=counter,
                                    saving=total-len(wire)))
        replacement += all_removed
        epochs.append(dict(base=base, mode=mode, size=billed, pairs=len(eligible),
                           no_pairs=all_removed, samples=samples))
    assert next(it, None) is None and cursor == len(wire)
    return dict(epochs=epochs, counts=dict(stats), scalar_depth=max(scalar),
                period_depth=max(periodic), drop_pairs=min(replacement, len(raw)))
