# SPDX-License-Identifier: Apache-2.0
"""Paired body sizes. Run with paths to the full and control dynamic libraries."""
import ctypes as ct
from collections import Counter
from hashlib import sha256
import json
import sys

from cases import cases
from ref import TAGS, inspect_body


def oracle(raw, modal):
    """Independent exact minimum. Compare prices over all widths, even losers."""
    def price(lane):
        def sparse(symbols, tag, fixed):
            hist = Counter(symbols)
            base = min(hist, key=lambda v: (-hist[v], v))
            misses = [i for i, v in enumerate(symbols) if v != base]
            k = len(misses)
            common = fixed + k
            indices = sum(max(1, ((i - j - 1).bit_length() + 6) // 7)
                          for i, j in zip(misses, [-1] + misses))
            return [(common + (len(symbols) + 7) // 8, tag, k),
                    (common + max(1, (k.bit_length() + 6) // 7) + indices, tag + 1, k)]

        if len(lane) == 1:
            return 2, 0, 0
        if lane.count(lane[0]) == len(lane):
            return 2, 1, 0
        options = [(1 + len(lane), 0, 0)]
        if modal:
            options.extend(sparse(lane, 2, 2))
        steps = bytes((b - a) % 256 for a, b in zip(lane, lane[1:]))
        options.extend(sparse(steps, 4, 3))
        return min(options)

    def price_width(w):
        cols = [price(raw[j::w]) for j in range(w)]
        return (10 + sum(length for length, _, _ in cols), w,
                [(TAGS[t], length, k) for length, t, k in cols])
    return min(price_width(w) for w in range(1, min(32, len(raw)) + 1))


def library(path):
    lib = ct.CDLL(path)
    lib.i4c_enc.argtypes = lib.i4c_dec.argtypes = [
        ct.c_void_p, ct.c_size_t, ct.c_void_p, ct.c_size_t]
    lib.i4c_enc.restype = ct.c_size_t
    lib.i4c_dec.restype = ct.c_int
    return lib


def score(lib, raw, modal):
    n = len(raw)
    size, width, cols = oracle(raw, modal)
    poison = b"\xa7" * (n + 1)
    dst = ct.create_string_buffer(poison, n + 1)
    z = lib.i4c_enc(raw, n, dst, n)
    assert z == (size if size < n else 0)
    assert dst.raw[z:] == poison[z:]
    if not z:
        return dict(status="decline", best_candidate=size, used=n)
    body = dst.raw[:z]
    actual, info = inspect_body(body, n)
    assert actual == raw and width == body[5] and cols == info
    assert z == 10 + sum(cost for _, cost, _ in info)
    dst.raw = poison
    assert not lib.i4c_dec(body, z, dst, n) and dst.raw == raw + poison[n:]
    return dict(status="accepted", used=z, width=width, columns=cols,
                body_sha256=sha256(body).hexdigest())


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("enable assertions")
    full, control = map(library, sys.argv[1:])
    seen = set()
    for name, raw in cases():
        digest = sha256(raw).hexdigest()
        assert digest not in seen
        seen.add(digest)
        a = score(full, raw, True)
        b = score(control, raw, False)
        d = a["used"] - b["used"]
        assert d <= 0
        print(json.dumps(dict(case=name, n=len(raw), sha256=digest, full=a,
                              no_modal=b, delta=d), separators=(",", ":")), flush=True)
    assert len(seen) == 13
