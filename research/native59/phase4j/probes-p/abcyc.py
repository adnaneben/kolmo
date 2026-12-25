#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane P): new file, not Codex code. Measurement script of lane P (lanes/P.md); not built.
"""lane P: interleaved A/B cycle counts of two or more encoder command lines on panel files, one thread.
usage: abcyc.py REPS PANEL.tsv[,PANEL2.tsv] NAME=ENV:BIN [NAME=ENV:BIN ...]   (ENV like KW_POLICY=9, or '-' for none)
For every file the binaries are run in turn, REPS rounds (A B C A B C ...), each under /usr/bin/time -l; the
MINIMUM cycles of each binary per file is kept (the least disturbed run on a shared machine), and the median as a
second view. AB_THREADS=N sets KW_THREADS (default 1); AB_METRIC=wall measures wall seconds instead of cycles
(the 'real' of time -l; per-file columns are then milliseconds, totals MB/s). Prints per-file cycles per byte and the totals of the 18 small (panel-quick) and 12 larger
(panel-rest) files, and all of them. Encode only unless AB_OP=d (then each NAME's own frame is decoded).
Output frames are compared between the binaries (same bytes expected unless a verdict changed): 'diff' marks a file."""
import os, re, subprocess, sys, tempfile, statistics
reps = int(sys.argv[1]); panels = sys.argv[2].split(','); specs = []
for a in sys.argv[3:]:
    name, rest = a.split('=', 1); env, binp = rest.split(':', 1); specs.append((name, env, binp))
op = os.environ.get('AB_OP', 'c')
files = []
for pf in panels:
    for line in open(pf):
        f = line.rstrip('\n').split('\t')
        if len(f) >= 4 and f[2].isdigit(): files.append((os.path.basename(pf), int(f[2]), f[3]))
tmp = tempfile.mkdtemp(prefix='abcyc')
def cyc(cmd, env):
    e = dict(os.environ, KW_THREADS=os.environ.get('AB_THREADS', '1'))
    if env != '-':
        for kv in env.split(','): k, v = kv.split('='); e[k] = v
    r = subprocess.run(['/usr/bin/time', '-l'] + cmd, env=e, capture_output=True, text=True)
    if r.returncode: sys.exit('failed: %s\n%s' % (cmd, r.stderr[-500:]))
    if os.environ.get('AB_METRIC') == 'wall': return float(re.search(r'([\d.]+) real', r.stderr).group(1))
    return int(re.search(r'(\d+)\s+cycles elapsed', r.stderr).group(1))
tot = {}
print('%-34s %10s ' % ('file', 'bytes') + ' '.join('%10s %8s' % (s[0][:10], 'med') for s in specs) + '  frames')
for panel, n, path in files:
    mins = {s[0]: [] for s in specs}; outs = {}
    for s in specs:
        o = os.path.join(tmp, s[0] + '.kw'); outs[s[0]] = o
        if op == 'd': cyc([s[2], 'c', path, o], s[1])
    for r in range(reps):
        for name, env, binp in specs:
            o = outs[name]
            if op == 'c': mins[name].append(cyc([binp, 'c', path, o], env))
            else: mins[name].append(cyc([binp, 'd', o, os.path.join(tmp, 'x')], '-'))
    same = len(set(open(outs[s[0]], 'rb').read() for s in specs)) == 1
    sc = 1000.0 if os.environ.get('AB_METRIC') == 'wall' else 1.0 / n
    print('%-34s %10d ' % (os.path.basename(path)[:34], n) +
          ' '.join('%10.1f %8.1f' % (min(mins[s[0]]) * sc, statistics.median(mins[s[0]]) * sc) for s in specs) +
          ('  same' if same else '  diff'))
    for s in specs:
        for key in (panel, 'all'):
            t = tot.setdefault((key, s[0]), [0, 0, 0]); t[0] += min(mins[s[0]]); t[1] += statistics.median(mins[s[0]]); t[2] += n
wall = os.environ.get('AB_METRIC') == 'wall'
for key in sorted(set(k for k, _ in tot)):
    f = (lambda t, i: t[2] / t[i] / 1e6) if wall else (lambda t, i: t[i] / t[2])
    print('TOTAL %-28s ' % key + ' '.join('%10.2f %8.2f' % (f(tot[(key, s[0])], 0), f(tot[(key, s[0])], 1)) for s in specs))
import shutil
shutil.rmtree(tmp, ignore_errors=True)
