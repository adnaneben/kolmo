#!/usr/bin/env python3
# CLAUDE 2026-12-25 (lane DR, step 0): least-squares fit of the model decoder's cycles on decision counts, per
# block-sorted string (lane Q's method, lanes/Q.md section 1; Q's fit2.py was not kept, this is a new script).
#   fit.py STATS_DIR CYC.tsv PRESET
# STATS_DIR/<string>.<preset>.stats: pjdrive-stats -b stderr ("... hdr B/cnt len0 B/cnt lenE B/cnt mant B/cnt t0 ..");
# CYC.tsv: cycab.py rows (round, arm, preset, load, name, n, z, enc_c/B, enc_i/B, dec_c/B, dec_i/B, ...);
# the decode cycles per string are the median over rounds of the first arm (dec_c/B x n).
import sys, re, os, statistics, collections

def lstsq(X, y):
    # normal equations, Gaussian elimination with partial pivoting (no numpy on this machine)
    k = len(X[0])
    A = [[sum(X[i][a] * X[i][b] for i in range(len(X))) for b in range(k)] + [sum(X[i][a] * y[i] for i in range(len(X)))] for a in range(k)]
    for c in range(k):
        p = max(range(c, k), key=lambda r: abs(A[r][c])); A[c], A[p] = A[p], A[c]
        for r in range(k):
            if r != c:
                f = A[r][c] / A[c][c]
                A[r] = [A[r][j] - f * A[c][j] for j in range(k + 1)]
    return [A[c][k] / A[c][c] for c in range(k)]

sd, cyc, preset = sys.argv[1], sys.argv[2], sys.argv[3]
arm = sys.argv[4] if len(sys.argv) > 4 else None
dc = collections.defaultdict(list); di = collections.defaultdict(list); nn = {}
for l in open(cyc):
    c = l.rstrip('\n').split('\t')
    if len(c) < 11 or c[4] == 'TOTAL' or c[2] != preset: continue
    if arm and c[1] != arm: continue
    if arm is None: arm = c[1]
    if c[1] != arm: continue
    name = os.path.basename(c[4]); n = int(c[5])
    nn[name] = n
    dc[name].append(float(c[9]) * n); di[name].append(float(c[10]) * n)
rows = []
for name in sorted(nn):
    p = os.path.join(sd, '%s.%s.stats' % (name, preset))
    if not os.path.exists(p): continue
    t = open(p).read()
    cnt = {k: int(v) for k, v in re.findall(r' (hdr|len0|lenE|mant|t\d+\+?) [\d.]+/(\d+)', t)}
    head = sum(v for k, v in cnt.items() if k.startswith('t'))
    rows.append((name, nn[name], head, cnt['len0'], cnt['lenE'], cnt['mant'], cnt['hdr'],
                 statistics.median(dc[name]), statistics.median(di[name])))
X = [[r[2], r[3], r[4], r[1]] for r in rows]  # lenE == mant per run (e each): one column
for k, col in ((7, 'cycles'), (8, 'instr')):
    y = [r[k] for r in rows]
    w = [1 / r[1] ** 0.5 for r in rows]
    coef = lstsq([[v * w[i] for v in X[i]] for i in range(len(X))], [y[i] * w[i] for i in range(len(y))])
    pred = [sum(a * b for a, b in zip(x, coef)) for x in X]
    tot = sum(y)
    parts = [sum(X[i][j] * coef[j] for i in range(len(X))) for j in range(4)]
    print('%s %s: per head decision %.2f, per run %.2f, per unit of e (one later exponent step + one mantissa bit) %.2f, '
          'per byte %.3f' % (preset, col, *coef))
    print('   shares of the total: head %.1f%%, runs %.1f%%, e-steps %.1f%%, bytes %.1f%%;'
          ' run+length work (runs + e-steps) %.1f%%; fit error (sum |res| / total) %.2f%%' %
          tuple([100 * p / tot for p in parts] + [100 * (parts[1] + parts[2]) / tot,
                                           100 * sum(abs(a - b) for a, b in zip(y, pred)) / tot]))
tr = sum(r[3] for r in rows); tb = sum(r[1] for r in rows)
print('   %d strings, %d bytes, %d runs (%.2f B/run), head decisions %d (%.2f per run), later steps %d, mantissa %d' %
      (len(rows), tb, tr, tb / tr, sum(r[2] for r in rows), sum(r[2] for r in rows) / tr,
       sum(r[4] for r in rows), sum(r[5] for r in rows)))
