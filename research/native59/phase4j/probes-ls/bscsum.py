#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Summary of bsccurve.sh rows: per file and switch, the minimum
# encode cycles per input byte over the reps, the output size, the peak RSS, and the change against -b4 of the same
# preprocessing setting (the block-size penalty curve of bsc, whole process: sort + coder (+ LZP without -p)).
#   bscsum.py bsc.tsv
import sys
rows = {}
order = []
for l in open(sys.argv[1]):
    f, sw, rep, cyc, ins, rss, out, load = l.rstrip('\n').split('\t')
    k = (f, sw)
    if k not in rows:
        rows[k] = []
        order.append(k)
    rows[k].append((int(cyc), int(out), int(rss), float(load)))
size = {}
import os
ind = '/private/tmp/claude-501/s/022577916842/scratchpad/ls/in'
print('| file | switch | enc c/B (min) | vs -b4 (same -p) | out bytes | peak RSS MiB | load1 |')
print('|---|---|---:|---:|---:|---:|---|')
for f, sw in order:
    n = os.path.getsize(os.path.join(ind, f))
    r = rows[(f, sw)]
    c = min(x[0] for x in r) / n
    b = min(x[0] for x in rows[(f, '-b4p' if sw.endswith('p') else '-b4')]) / n
    print('| %s | %s | %.1f | %+.1f%% | %d | %.0f | %s |' % (f, sw, c, 100 * (c / b - 1), r[0][1], max(x[2] for x in r) / 1048576,
                                                          '-'.join('%.1f' % x[3] for x in r)))
