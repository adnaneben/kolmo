#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code (after lane TF's probes-tf/stsum.py). Summary of stages_ls.py rows:
# per policy, the 30-file stage table in cycles per input byte (stage cycles = stage ns x process cycles / profiler total
# ns; per file the run with the fewest cycles is taken whole, as TF), then per file: total, sort, model, prefilter c/B
# per input byte, and from the LS_BLK lines the blocks (n -> m sorted), phase4j's own prefilter reduction (1 - sum m /
# sum n) and the sort's cycles per byte SORTED (sort cycles / sum m).
#   stsum_ls.py ROWS.tsv [ROWS2.tsv ...]   (several files: the minimum over all of them per policy and file)
import sys, collections
best = {}
for fn in sys.argv[1:]:
    rows = [l.rstrip('\n').split('\t') for l in open(fn)]
    h = rows[0]
    for r in rows[1:]:
        r = dict(zip(h, r))
        k = (r['policy'], r['file'])
        if k not in best or int(r['cyc']) < int(best[k]['cyc']):
            best[k] = r
NAMES = [c[:-3] for c in h if c.endswith('_ns') and c != 'total_ns']
for pol in sorted({k[0] for k in best}):
    fs = [best[k] for k in best if k[0] == pol]
    N = sum(int(r['bytes']) for r in fs)
    C = sum(int(r['cyc']) for r in fs)
    tot = collections.Counter()
    per = []
    for r in fs:
        k = int(r['cyc']) / max(1, int(r['total_ns']))
        d = {s: int(r[s + '_ns']) * k for s in NAMES}
        for s in NAMES:
            tot[s] += d[s]
        per.append((r, d))
    print('policy %s: %d files, %d bytes, %.2f c/B (%.1f Mc); load1 %s..%s' % (
        pol, len(fs), N, C / N, C / 1e6, min(r['load1'] for r in fs), max(r['load1'] for r in fs)))
    for s in NAMES:
        if tot[s]:
            print('  %-10s %8.3f c/B %7.2f%%  %9.1f Mc' % (s, tot[s] / N, 100 * tot[s] / C, tot[s] / 1e6))
    print('  %-30s %9s %7s %7s %7s %7s | %-40s %7s %8s' % ('file', 'bytes', 'c/B', 'sort', 'model', 'prefil',
                                                         'blocks n->m (MB)', 'reduct', 'sort/m'))
    SN = SM = SC = 0
    for r, d in sorted(per, key=lambda x: -int(x[0]['bytes'])):
        n = int(r['bytes'])
        bl = [b.split(':') for b in r.get('blocks', '').split(';') if b]
        bn = sum(int(b[0]) for b in bl); bm = sum(int(b[1]) for b in bl)
        desc = ' '.join('%.1f->%.1f%s' % (int(b[0]) / 1e6, int(b[1]) / 1e6, 'c' if b[2] == '1' else '') for b in bl[:4])
        if len(bl) > 4: desc += ' +%d' % (len(bl) - 4)
        red = (1 - bm / bn) if bn else 0.0
        spm = d['sort'] / bm if bm else 0.0
        if n >= 1 << 20 and bm:
            SN += n; SM += bm; SC += d['sort']
        print('  %-30s %9d %7.1f %7.2f %7.2f %7.2f | %-40s %6.1f%% %8.2f' % (
            r['file'][:30], n, int(r['cyc']) / n, d['sort'] / n, d['model'] / n, d['prefilter'] / n, desc[:40], 100 * red, spm))
    if SM:
        print('  files >= 1 MiB: %.1f MB in, %.1f MB sorted (reduction %.2f%%), sort %.2f c/B per input byte, %.2f per byte sorted'
              % (SN / 1e6, SM / 1e6, 100 * (1 - SM / SN), SC / SN, SC / SM))
