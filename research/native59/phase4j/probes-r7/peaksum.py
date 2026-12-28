#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code. Summary of the per-file peaks (proofs_r7.sh peaks):
#   python3 -I peaksum.py ENCPEAKS.tsv DECPEAKS.log [AA-DECPEAKS.log]
# Encoder (lane M1's mem.py rows, p4j-r6fix against p4j-r7): per threads, the largest rise and the smallest change of
# ru_maxrss and of the peak footprint over files x policies, the cases above +1 MiB (the round's encoder limit), and
# each policy's maximum over the files (ROUND7.md: no preset's maximum peak higher than the base's).
# Decoder (lane D1's peaks.sh lines, MiB with two decimals, so 10 KiB steps; max of 3 alternated decodes): per threads,
# the change of ru_maxrss and of the footprint, the cases above +16 KiB (the decoder limit), each policy's maximum;
# with an A/A log (p4j-r6fix against a byte copy, same script), the same counts for the noise.
import sys, collections
enc, dec = sys.argv[1], sys.argv[2]
aa = sys.argv[3] if len(sys.argv) > 3 else None
MiB = 2**20
R = collections.defaultdict(dict)
ls = list(open(enc)); h = ls[0].rstrip("\n").split("\t")
for l in ls[1:]:
    r = dict(zip(h, l.rstrip("\n").split("\t")))
    R[(r["file"], r["policy"], r["threads"])][r["bin"]] = r
for t in ("1", "4"):
    ks = [k for k in R if k[2] == t and len(R[k]) == 2]
    for m in ("e_rss", "e_fp"):
        d = sorted((int(R[k]["p4j-r7"][m]) - int(R[k]["p4j-r6fix"][m]), k) for k in ks)
        above = [x for x in d if x[0] > MiB]
        print("enc T=%s %-5s cases %d: max rise %+.1f KiB (%s p%s), smallest change %+.1f KiB (%s p%s); above +1 MiB: %d" % (
            t, m, len(d), d[-1][0] / 1024, d[-1][1][0], d[-1][1][1], d[0][0] / 1024, d[0][1][0], d[0][1][1], len(above)))
    same = sum(R[k]["p4j-r7"]["sha"] == R[k]["p4j-r6fix"]["sha"] for k in ks)
    print("enc T=%s output sha equal: %d of %d" % (t, same, len(ks)))
    for m in ("e_rss", "e_fp"):
        cells = []
        for p in sorted({k[1] for k in ks}, key=int):
            a = max(int(R[k]["p4j-r6fix"][m]) for k in ks if k[1] == p) / MiB
            b = max(int(R[k]["p4j-r7"][m]) for k in ks if k[1] == p) / MiB
            cells.append("p%s %.2f -> %.2f" % (p, a, b))
        print("enc T=%s %-5s policy maxima (MiB): %s" % (t, m, "; ".join(cells)))

def readdec(fn):
    out = {}
    for l in open(fn):
        f = l.split()
        if len(f) < 13 or f[0] != "d": continue
        try: a, b, c, e = (float(f[i]) for i in (-8, -6, -3, -1))
        except ValueError: continue
        out[(f[1], f[2], f[3])] = (a, b, c, e)
    return out

def decsum(lab, D):
    for t in ("T=1", "T=4"):
        ks = [k for k in D if k[2] == t]
        if not ks: continue
        dr = sorted((D[k][2] - D[k][0], k) for k in ks); df = sorted((D[k][3] - D[k][1], k) for k in ks)
        ab = sum(1 for k in ks if D[k][2] - D[k][0] > 16 / 1024 or D[k][3] - D[k][1] > 16 / 1024)
        print("%s %s cases %d: rss change %+.2f .. %+.2f MiB (max at %s %s), fp change %+.2f .. %+.2f MiB (max at %s %s); "
              "above +16 KiB (either): %d; mean fp change %+.4f MiB" % (
              lab, t, len(ks), dr[0][0], dr[-1][0], dr[-1][1][0], dr[-1][1][1], df[0][0], df[-1][0], df[-1][1][0],
              df[-1][1][1], ab, sum(x[0] for x in df) / len(df)))
        cells = []
        for p in sorted({k[1] for k in ks}):
            kk = [k for k in ks if k[1] == p]
            cells.append("%s rss %.2f -> %.2f fp %.2f -> %.2f" % (p, max(D[k][0] for k in kk), max(D[k][2] for k in kk),
                                                              max(D[k][1] for k in kk), max(D[k][3] for k in kk)))
        print("%s %s policy maxima (MiB): %s" % (lab, t, "; ".join(cells)))

decsum("dec r6fix->r7", readdec(dec))
if aa: decsum("dec A/A      ", readdec(aa))
