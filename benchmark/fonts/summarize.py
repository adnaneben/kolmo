#!/usr/bin/env python3
"""Totals of run.sh's sizes TSV (and misfire.sh's), per kind of font and overall.

usage: summarize.py sizes.tsv [misfire.tsv]
Kinds come from the corpus names (make_corpus.py): pdf_*.cff, pdf_*.ttf, sys_*.otf, sys_*.ttc, sys_*.ttf.
The paq8 column is totalled only on its subset, next to Kolmo -U of this build on the same files.
"""
import sys
from collections import defaultdict


def rows(p):
    with open(p) as f:
        h = f.readline().rstrip("\n").split("\t")
        return h, [dict(zip(h, l.rstrip("\n").split("\t"))) for l in f if l.strip()]


def kind(name):
    src = name.split("_", 1)[0]
    return src + " " + name.rsplit(".", 1)[-1].lower()


h, rs = rows(sys.argv[1])
cols = [c for c in h[1:] if c not in ("woff2", "paq8")]
tot = defaultdict(lambda: defaultdict(int)); cnt = defaultdict(int)
fb = defaultdict(int)
for r in rs:
    for k in (kind(r["file"]), "all"):
        cnt[k] += 1
        for c in cols:
            tot[k][c] += int(r[c])
    for L in "359U":
        if int(r["build" + L]) >= int(r["main" + L]):
            fb[L] += 1
print("| kind | files | " + " | ".join(cols) + " |")
print("|" + "---|" * (len(cols) + 2))
for k in sorted(tot, key=lambda x: (x == "all", x)):
    print(f"| {k} | {cnt[k]} | " + " | ".join(f"{tot[k][c]:,}" for c in cols) + " |")
print()
print("files where this build is not smaller than main (the font frame lost, or the file is not a font the route takes): "
      + ", ".join(f"-{L} {fb[L]}" for L in "359U"))
pq = [r for r in rs if r.get("paq8", "-") not in ("-", "")]
if pq:
    s = lambda c: sum(int(r[c]) for r in pq)
    print(f"paq8px -8 subset ({len(pq)} files, {s('bytes'):,} B): paq8 {s('paq8'):,}  build -U {s('buildU'):,}  "
          f"main -U {s('mainU'):,}  xz {s('xz9e'):,}  brotli {s('brotli11'):,}")
if len(sys.argv) > 2:
    h, ms = rows(sys.argv[2])
    print()
    print(f"planner misfire ({len(ms)} files): " + "  ".join(f"{c} {sum(int(r[c]) for r in ms):,}" for c in h[1:]))
    worst = sorted(ms, key=lambda r: int(r["mainU_none"]) - int(r["mainU"]))[:5]
    for r in worst:
        print(f"  {r['file']}: -U main {int(r['mainU']):,} / none {int(r['mainU_none']):,} / build {int(r['buildU']):,};"
              f" -9 main {int(r['main9']):,} / none {int(r['main9_none']):,} / build {int(r['build9']):,}")
