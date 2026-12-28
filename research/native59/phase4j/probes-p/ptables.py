#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane P): new file, not Codex code. Tables of lanes/P.md from bench rows; not built.
"""usage: ptables.py ROWS.tsv SMALL_PANEL.tsv
Per panel (all 30, the 18 small files of SMALL_PANEL, the 12 others) and codec: output bytes, encode/decode cycles
and instructions per input byte, largest encode/decode peak (MiB). Then per file: peak encode MiB of each codec, and
the files whose encode instructions or bytes differ between p4j-r3-X and p4j-p-X."""
import sys, collections
rows = [l.rstrip('\n').split('\t') for l in open(sys.argv[1])]
h = rows[0]; rows = rows[1:]
ix = {k: i for i, k in enumerate(h)}
small = {l.split('\t')[3].strip() for l in open(sys.argv[2]) if l.strip()}
R = collections.defaultdict(dict)
for r in rows:
    R[r[ix['codec']]][r[ix['file']]] = r
codecs = list(R)
files = sorted(set.intersection(*(set(R[c]) for c in codecs)))
def tot(c, fs):
    g = lambda k: sum(float(R[c][f][ix[k]]) for f in fs)
    n = g('in')
    return (int(g('out')), g('e_cyc') / n, g('d_cyc') / n, g('e_instr') / n, g('d_instr') / n,
            max(float(R[c][f][ix['e_mem']]) for f in fs) / 1048576, max(float(R[c][f][ix['d_mem']]) for f in fs) / 1048576)
for name, fs in (('all', files), ('small', [f for f in files if f in small]), ('larger', [f for f in files if f not in small])):
    print('## %s: %d files' % (name, len(fs)))
    print('| codec | bytes | enc cyc/B | dec cyc/B | enc instr/B | dec instr/B | enc peak MiB | dec peak MiB |')
    print('|---|---|---|---|---|---|---|---|')
    for c in codecs:
        t = tot(c, fs)
        print('| %s | %s | %.1f | %.1f | %.1f | %.1f | %.0f | %.0f |' % (c, format(t[0], ','), *t[1:]))
for a, b in (('p4j-r3-lite', 'p4j-p-lite'), ('p4j-r3-mix', 'p4j-p-mix')):
    if a not in R or b not in R: continue
    print('## %s -> %s per file: encode instructions, bytes' % (a, b))
    for f in files:
        ea, eb = float(R[a][f][ix['e_instr']]), float(R[b][f][ix['e_instr']])
        oa, ob = int(R[a][f][ix['out']]), int(R[b][f][ix['out']])
        print('%-36s %+6.2f%% instr  %s  peak %.1f -> %.1f MiB' % (f.split('/')[-1][:36], 100 * (eb / ea - 1), 'same bytes' if oa == ob else 'BYTES %d -> %d' % (oa, ob),
              float(R[a][f][ix['e_mem']]) / 1048576, float(R[b][f][ix['e_mem']]) / 1048576))
