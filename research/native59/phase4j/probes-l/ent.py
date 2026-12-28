# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
import sys, math
from collections import Counter
def h(c, n): return -sum(v / n * math.log2(v / n) for v in c.values())
for p in sys.argv[1:]:
    d = open(p, 'rb').read(); n = len(d)
    s = max(n // 64, 1 << 15) // 16 * 16; k = 16; L = s // k
    smp = b''.join(d[(2 * c + 1) * n // (2 * k) - L // 2:][:L] for c in range(k))
    raw = Counter(smp)
    out = ['%s n=%d s=%d eraw=%.3f' % (p.split('/')[-1][:24], n, s, h(raw, len(smp)))]
    for lag in (1, 2, 4, 8):
        c = Counter((smp[i] - smp[i - lag]) & 255 for i in range(lag, len(smp)))
        out.append('ed%d=%.3f' % (lag, h(c, len(smp) - lag)))
    print(' '.join(out))
