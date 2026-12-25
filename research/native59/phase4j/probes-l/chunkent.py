#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
"""lane L: per-chunk min(order-0 entropy of raw, lag-1..32 differences) for the 16 trial chunks of n/1024 bytes
(the positions j_enc_split() uses). usage: chunkent.py FILE [PREFIX_MiB ...]"""
import sys, math
def h(b):
    c = [0] * 256
    for v in b: c[v] += 1
    n = len(b)
    return -sum(x / n * math.log2(x / n) for x in c if x)
def chunks(x):
    n = len(x); k = 16; s = max(n // 64, 32768) // k * k; ln = s // k
    out = []
    for c in range(k):
        o = (2 * c + 1) * n // (2 * k) - ln // 2
        p = x[o:o + ln]
        e = [h(p)]
        for j in range(6):
            L = 1 << j
            e.append(h(bytes(((p[i] - (p[i - L] if i >= L else 0)) & 255) for i in range(len(p)))))
        out.append(min(e))
    return out
d = open(sys.argv[1], 'rb').read()
sizes = [int(a) * 1048576 for a in sys.argv[2:]] or [len(d)]
for n in sizes:
    v = chunks(d[:n])
    print('%-12s n=%d min %.2f mean %.2f  %s' % (sys.argv[1].split('/')[-1][:12], n, min(v), sum(v) / len(v), ' '.join('%.1f' % e for e in v)))
