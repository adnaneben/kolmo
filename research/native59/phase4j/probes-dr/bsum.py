#!/usr/bin/env python3
# CLAUDE 2026-12-25 (lane DR): totals of bench.py rows: per codec, bytes, encode and decode cycles per input byte,
# instructions; then each codec against REF-<preset> (default p4j-rf).   bsum.py ROWS... [-r REFPREFIX]
import sys, collections
args = sys.argv[1:]; ref = 'p4j-rf'
if '-r' in args: k = args.index('-r'); ref = args[k + 1]; args = args[:k] + args[k + 2:]
B = '/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/'
t = collections.defaultdict(lambda: [0, 0, 0, 0, 0, 0, 0]); bad = 0
for f in args:
    for l in open(f if f.startswith('/') else B + f):
        p = l.rstrip('\n').split('\t')
        if p[0] == 'family': continue
        if p[6] != 'ok': bad += 1; continue
        x = t[p[3]]
        x[0] += int(p[4]); x[1] += int(p[5]); x[2] += int(p[8]); x[3] += int(p[13]); x[4] += int(p[7]); x[5] += int(p[12]); x[6] += 1
print('rows not ok:', bad)
for c in sorted(t):
    x = t[c]; pr = c.rsplit('-', 1)[1]
    r = t.get('%s-%s' % (ref, pr))
    s = '%-22s files %3d out %11d enc %7.2f dec %7.2f c/B  dec i/B %6.1f' % (c, x[6], x[1], x[2] / x[0], x[3] / x[0], x[5] / x[0])
    if r and r is not x and r[0] == x[0]:
        s += '   vs %s: enc %+.2f%% dec %+.2f%% (dec instr %+.3f%%)' % (ref, 100 * (x[2] / r[2] - 1), 100 * (x[3] / r[3] - 1), 100 * (x[5] / r[5] - 1))
    print(s)
