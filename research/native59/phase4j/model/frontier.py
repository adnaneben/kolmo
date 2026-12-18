#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""frontier.py: what per-block preset rules would give, from measure.sh results.

WHAT: for the rule "strong if runs/n <= a, else fast if <= b, else mix if <= c, else lite" it tries a grid of
      (a, b, c) over RESDIR/TAG.{lite,mix,fast,strong}.tsv and prints, for each cap on the larger of the encode and
      decode instructions per byte, the three smallest totals, against codec 18's bytes on the same 26 files.
      The thresholds it finds are FITTED TO THE 29 DEVELOPMENT BLOCKS: read the output as the shape of the
      size-against-work curve of the four presets, not as a rule to ship.
WHO:  Claude, 2026-12-17, lane D of the native codec performance programme. New file.

Usage: frontier.py RESDIR TAG [CAP...]        (caps default to 200 225 250 275 300)
"""
import sys, os, itertools
res, tag = sys.argv[1], sys.argv[2]
caps = [float(x) for x in sys.argv[3:]] or [200, 225, 250, 275, 300]
B = os.environ.get("PJ_BENCH", os.path.expanduser("~/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"))
SKIP = ("corpus-grp3.bzip2.zip", "real-brew-test.mp3", "p07_ectl_search_loupe@2x.giflib.gif",
        "pdf_337e58bc_digital_govt_architecture_2022.12.cff", "webster4m")
P = ["lite", "mix", "fast", "strong"]
d = {}
for p in P:
    for l in open(f"{res}/{tag}.{p}.tsv"):
        f = l.rstrip("\n").split("\t")
        if f[0].rsplit(".b", 1)[0] in SKIP: continue
        d.setdefault(f[0], {})[p] = (int(f[1]), int(f[3]), int(f[4]), float(f[5]), float(f[6]))
names = set(k.rsplit(".b", 1)[0] for k in d)
c18 = 0
for q in ("quick", "rest"):
    for l in open(f"{B}/rows-{q}.tsv"):
        f = l.rstrip("\n").split("\t")
        if f[3] == "c18" and os.path.basename(f[2]) in names: c18 += int(f[5])
N = sum(v["lite"][0] for v in d.values())
blocks = [(v["lite"][1] / v["lite"][0], v) for v in d.values()]
def rule(a, b, c):
    z = e = dd = 0
    for r, v in blocks:
        p = "strong" if r <= a else "fast" if r <= b else "mix" if r <= c else "lite"
        n = v[p][0]; z += v[p][2]; e += v[p][3] * n; dd += v[p][4] * n
    return z, e / N, dd / N
grid = [0, 0.08, 0.11, 0.13, 0.16, 0.18, 0.2, 0.25, 0.3, 0.32, 0.35, 0.4, 0.47, 0.53, 0.6, 0.7, 0.8, 0.85, 0.93, 2.0]
allr = []
for a, b, c in itertools.combinations_with_replacement(grid, 3):
    z, e, dd = rule(a, b, c)
    allr.append((z, max(e, dd), e, dd, a, b, c))
print(f"c18 {c18}  n {N}  blocks {len(blocks)}")
for cap in caps:
    ok = sorted(x for x in allr if x[1] <= cap)[:3]
    for z, m, e, dd, a, b, c in ok:
        print(f"cap {cap:5.0f}: strong<={a:.2f} fast<={b:.2f} mix<={c:.2f} else lite  bytes {z} {100 * (z / c18 - 1):+.2f}%  enc {e:.0f} dec {dd:.0f}")
