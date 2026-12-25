#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): new file, not Codex code. Summary of pw_en.py rows: per codec pair the sum over the
# files of the median encode and decode walls (s), the change, the maximum ru_maxrss and footprint (MiB), bytes compared.
#   python3 -I pwsum.py ROWS.tsv...
import sys, csv
R = {}
for f in sys.argv[1:]:
    for r in csv.DictReader(open(f), delimiter="\t"):
        R.setdefault(r["codec"], {}).setdefault(r["file"], []).append(r)
def s(c, k): return sum(sum(float(r[k]) for r in v) / len(v) for v in R[c].values())
def m(c, k): return max(int(r[k]) for v in R[c].values() for r in v) / 2**20
for a, b in (("p4j-r6fix-lite", "p4j-en-lite"), ("p4j-r6fix-mix", "p4j-en-mix"), ("p4j-r6fix-fast", "p4j-en-fast"),
             ("p4j-en-lite", "p4j-en-aa-lite")):
    if a not in R or b not in R: continue
    same = all(R[a][x][0]["out"] == R[b][x][0]["out"] for x in R[a])
    e = (s(a, "e_med"), s(b, "e_med")); d = (s(a, "d_med"), s(b, "d_med"))
    print(f"{a:>15} -> {b:<15} {len(R[a])} files  enc {e[0]:.3f} -> {e[1]:.3f} s ({100 * (e[1] / e[0] - 1):+.2f}%)"
          f"  dec {d[0]:.3f} -> {d[1]:.3f} s ({100 * (d[1] / d[0] - 1):+.2f}%)"
          f"  rss enc {m(a, 'e_rss'):.1f} -> {m(b, 'e_rss'):.1f}  fp enc {m(a, 'e_fp'):.1f} -> {m(b, 'e_fp'):.1f} MiB"
          f"  {'bytes same' if same else 'BYTES DIFFER'}")
