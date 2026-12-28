#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
"""lane L: encoder (and decoder) peak footprint per panel file, BIN at policies 7..12 against C18, at THREADS (env T,
default 1). Prints one line per file and a count of files where p4j's encoder peak is above codec 18's.
usage: encpeak.py BIN C18 PANEL.tsv..."""
import os, re, subprocess, sys, tempfile
bin_, c18 = sys.argv[1], sys.argv[2]
T = os.environ.get('T', '1')
files = []
for pf in sys.argv[3:]:
    for line in open(pf):
        f = line.rstrip('\n').split('\t')
        if len(f) >= 4 and f[2].isdigit(): files.append(f[3])
tmp = tempfile.mkdtemp(dir=os.path.dirname(os.path.abspath(__file__)))
o, d = os.path.join(tmp, 'o'), os.path.join(tmp, 'd')
def peak(cmd, pol):
    r = subprocess.run(['/usr/bin/time', '-l'] + cmd, env=dict(os.environ, KW_POLICY=pol, KW_THREADS=T), capture_output=True, text=True)
    assert r.returncode == 0, (cmd, r.stderr[-300:])
    return int(re.search(r'(\d+)\s+peak memory footprint', r.stderr).group(1)) / 1048576
above = {}; dabove = {}
for p in files:
    ce = peak([c18, 'c', p, o], '0'); cd = peak([c18, 'd', o, d], '0')
    row = []
    for pol in ('7', '8', '9', '10', '11', '12'):
        e = peak([bin_, 'c', p, o], pol); dd = peak([bin_, 'd', o, d], pol)
        assert open(d, 'rb').read() == open(p, 'rb').read(), (p, pol)
        if e > ce: above.setdefault(pol, []).append(os.path.basename(p))
        if dd > cd: dabove.setdefault(pol, []).append('%s(%.0f/%.0f)' % (os.path.basename(p)[:20], dd, cd))
        row.append('%.0f/%.0f' % (e, dd))
    print('%-36s c18 %.0f/%.0f  p7-12 %s' % (os.path.basename(p)[:36], ce, cd, ' '.join(row)), flush=True)
for f in (o, d):
    if os.path.exists(f): os.remove(f)
os.rmdir(tmp)
print('encoder above c18:', {k: v for k, v in above.items()} or 'none')
print('decoder above c18:', dabove or 'none')
