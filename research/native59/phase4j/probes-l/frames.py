#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md); not built.
"""lane L: encode panel files with BIN at POLICY into DIR (name.POLICY.kwb) and print each frame's blocks.
usage: frames.py BIN POLICY DIR PANEL.tsv [...]   (THREADS env: KW_THREADS, default 1)
       frames.py --parse FILE..."""
import os, subprocess, sys, struct
MODES = ['RAW', 'COLUMN', 'DIRECT_RUN', 'STATIC', 'DIFFERENCE', 'COPIED', 'COPIED_COLUMN', 'DELTA', 'MEAN']
def parse(path):
    d = open(path, 'rb').read()
    if d[:4] != b'KWB1': return 'not KWB1'
    w = struct.unpack_from('<I', d, 16)[0]
    if not w >> 31: return 'stored'
    f = d[20:20 + (w & 0x7fffffff)]
    if f[:3] != b'P4J': return f[:4]
    v = f[3]; n, blk = struct.unpack_from('<II', f, 4)
    cnt = (n + blk - 1) // blk if blk else 0
    pos = 16; out = []
    for i in range(cnt):
        z = struct.unpack_from('<I', f, pos)[0]; m, lag, R, cod = f[pos + 4:pos + 8]
        out.append('%s%s/c%d/%d' % (MODES[m] if m < 9 else m, '' if not lag else 'lag%d' % lag, cod, z))
        pos += 8 + 4 * R
    return 'v%d n=%d blk=%d %s' % (v, n, blk, ' '.join(out))
if sys.argv[1] == '--parse':
    for p in sys.argv[2:]: print(os.path.basename(p), parse(p))
    sys.exit()
bin_, pol, dir_ = sys.argv[1:4]
os.makedirs(dir_, exist_ok=True)
for pf in sys.argv[4:]:
    for line in open(pf):
        f = line.rstrip('\n').split('\t')
        if len(f) < 4 or not f[2].isdigit(): continue
        o = os.path.join(dir_, os.path.basename(f[3]) + '.' + pol + '.kwb')
        env = dict(os.environ, KW_POLICY=pol)
        subprocess.run([bin_, 'c', f[3], o], env=env, check=True)
        print('%-40s %10d %s' % (os.path.basename(f[3])[:40], os.path.getsize(o), parse(o)))
