#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
"""lane L: run the P4J_PROF binary on panel files, one thread; print per-file stage costs in cycles per input byte.
usage: profrun.py BIN POLICY PANEL.tsv [PANEL2.tsv ...]
cycles per ns is taken from /usr/bin/time -l (cycles elapsed) over the profiler's main span (total_ns)."""
import os, re, subprocess, sys, tempfile
bin_, pol = sys.argv[1], sys.argv[2]
files = []
for pf in sys.argv[3:]:
    for line in open(pf):
        f = line.rstrip('\n').split('\t')
        if len(f) >= 4 and f[2].isdigit():
            files.append((f[0], int(f[2]), f[3]))
out = tempfile.mktemp(dir=os.path.dirname(os.path.abspath(__file__)))
cols = ['shell', 'frame', 'trial', 'trialsort', 'trialrun', 'exacttrial', 'prefilter', 'copytrial', 'lane', 'alloc',
        'move', 'crc', 'autocount', 'krans', 'sort', 'model']
print('%-34s %9s %7s %7s ' % ('file', 'bytes', 'cyc/B', 'ovh') + ' '.join('%8s' % c[:8] for c in cols) + '   faults(ovh/sort/model)')
tot = {}
for fam, n, path in files:
    env = dict(os.environ, KW_POLICY=pol, KW_THREADS='1')
    r = subprocess.run(['/usr/bin/time', '-l', bin_, 'c', path, out], env=env, capture_output=True, text=True)
    cyc = int(re.search(r'(\d+)\s+cycles elapsed', r.stderr).group(1))
    st = {m.group(1): (int(m.group(2)), int(m.group(3))) for m in re.finditer(r'^PROF (\S+) (\d+) (\d+)$', r.stderr, re.M)}
    tns = int(re.search(r'PROF total_ns (\d+)', r.stderr).group(1))
    k = cyc / tns
    cb = {c: st.get(c, (0, 0))[0] * k / n for c in cols}
    ovh = sum(v for c, v in cb.items() if c not in ('sort', 'model'))
    fl = {c: st.get(c, (0, 0))[1] for c in cols}
    fo = sum(v for c, v in fl.items() if c not in ('sort', 'model'))
    print('%-34s %9d %7.1f %7.2f ' % (os.path.basename(path)[:34], n, cyc / n, ovh) +
          ' '.join('%8.2f' % cb[c] for c in cols) + '   %d/%d/%d' % (fo, fl['sort'], fl['model']))
    for c in cols:
        tot[c] = tot.get(c, 0) + cb[c] * n
    tot['_n'] = tot.get('_n', 0) + n
    tot['_c'] = tot.get('_c', 0) + cyc
os.unlink(out)
n = tot['_n']
print('%-34s %9d %7.1f %7.2f ' % ('TOTAL', n, tot['_c'] / n, sum(tot[c] for c in cols if c not in ('sort', 'model')) / n) +
      ' '.join('%8.2f' % (tot[c] / n) for c in cols))
