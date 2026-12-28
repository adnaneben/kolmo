import sys, collections
# per-file decode cycles of two codecs from bench.py rows (column 14 = d_cyc, 13 = d_instr)
B = '/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/'
A, Bn = sys.argv[1], sys.argv[2]
files = sys.argv[3:]
d = collections.defaultdict(list)
for f in files:
    for l in open(B + f):
        p = l.rstrip('\n').split('\t')
        if p[0] == 'family' or p[6] != 'ok':
            continue
        d[(p[2].split('/')[-1], p[3])].append((int(p[13]), int(p[12]), int(p[4])))
for preset in ['lite', 'mix', 'fast']:
    a = A + '-' + preset; b = Bn + '-' + preset
    rows = []; ta = tb = 0
    for (fn, cd), v in list(d.items()):
        if cd != a or (fn, b) not in d:
            continue
        w = d[(fn, b)]
        ca = sum(x[0] for x in v) / len(v); cb = sum(x[0] for x in w) / len(w)
        ia = sum(x[1] for x in v) / len(v); ib = sum(x[1] for x in w) / len(w)
        ta += ca; tb += cb
        rows.append((cb - ca, fn, ca, cb, ib / ia - 1, v[0][2]))
    rows.sort()
    if not rows:
        continue
    print(preset, a, round(ta / 1e6), b, round(tb / 1e6), '%+.2f%%' % (100 * (tb / ta - 1)))
    for r in rows[:5] + rows[-8:]:
        print('  %-40s %+8.1f Mc  base %8.1f Mc  %+.2f%%  instr %+.2f%%  n=%d' % (r[1][:40], r[0] / 1e6, r[2] / 1e6, 100 * (r[3] / r[2] - 1), 100 * r[4], r[5]))
