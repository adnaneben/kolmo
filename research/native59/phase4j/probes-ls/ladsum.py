#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Reads probes-il/stage_lv.sh summaries (logs/ladder.log, split.log,
# cands.log) and prints, per input and arm: the level sums L0, L1, L2+ and the whole sort (ns per input byte, minimum over
# rounds), plus the input's size from the scratch file (MiB) and, for arms other than the first, the change of the whole
# sort against the first arm (the base) and the A/A arm's change. Optional CPB=x converts ns to cycles (c/B = ns x GHz).
#   ladsum.py LOG [INPUT_DIR]
import os, re, sys
log = sys.argv[1]
ind = sys.argv[2] if len(sys.argv) > 2 else '/private/tmp/claude-501/s/022577916842/scratchpad/ls/in'
ghz = float(os.environ.get('CPB', '0') or 0)
rows = {}
order = []
for l in open(log):
    c = l.split()
    if len(c) < 18 or c[0] in ('file', 'MEAN') or c[0].startswith('#'):
        continue
    f, arm, lv = c[0], c[1], c[2]
    try:
        v = [float(x) for x in c[3:]]
    except ValueError:
        continue
    k = (f, arm)
    if k not in rows:
        rows[k] = {}
        order.append(k)
    rows[k][lv] = (v[-2], v[-1])   # level sum, whole sort
files = []
for f, a in order:
    if f not in files: files.append(f)
print('%-22s %7s %-12s %7s %7s %7s %7s %8s' % ('input', 'MiB', 'arm', 'L0', 'L1', 'L2+', 'sort', 'vs base'))
for f in files:
    arms = [a for (ff, a) in order if ff == f]
    # stage_lv.sh prints the first 14 characters of a name: take the scratch file that starts with them
    cand = sorted(x for x in os.listdir(ind) if x.startswith(f)) if os.path.isdir(ind) else []
    mib = os.path.getsize(os.path.join(ind, cand[0])) / 1048576 if cand else 0
    base = rows[(f, arms[0])]['L0'][1]
    for a in arms:
        r = rows[(f, a)]
        s = r['L0'][1]
        cv = lambda x: x * ghz if ghz else x
        print('%-22s %7.2f %-12s %7.2f %7.2f %7.2f %7.2f %+7.2f%%' % (f[:22], mib, a[:12], cv(r['L0'][0]), cv(r.get('L1', (0, 0))[0]),
              cv(r.get('L2+', (0, 0))[0]), cv(s), 100 * (s / base - 1)))
