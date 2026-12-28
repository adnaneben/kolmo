#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): new file, not Codex code. Summary of lane EN's bench.py rows (session.sh): for every
# policy, p4j-r6fix against p4j-en summed over the panel's files (encode and decode cycles and instructions), output
# bytes compared, the largest per-file encode-cycle change, and the A/A arm (p4j-en-aa-lite against p4j-en-lite).
#   python3 -I rowsum.py ROWS.tsv...
import sys, csv
rows = {}
for f in sys.argv[1:]:
    for r in csv.DictReader(open(f), delimiter="\t"):
        if r["rt"] != "ok": print("NOT OK", r["codec"], r["file"]); continue
        rows.setdefault(r["codec"], {})[r["file"]] = r
def tot(c, k, files): return sum(float(rows[c][x][k]) for x in files)
def cmp(a, b, label):
    files = sorted(set(rows.get(a, {})) & set(rows.get(b, {})))
    if not files: return
    n = sum(int(rows[a][x]["in"]) for x in files)
    same = all(rows[a][x]["out"] == rows[b][x]["out"] for x in files)
    out = [f"{label:<14} {len(files):>2} files"]
    for k in ("e_cyc", "e_instr", "d_cyc"):
        ta, tb = tot(a, k, files), tot(b, k, files)
        out.append(f"{k} {ta / n:7.2f} -> {tb / n:7.2f} /B ({100 * (tb / ta - 1):+.2f}%)")
    worst = max(files, key=lambda x: float(rows[b][x]["e_cyc"]) / float(rows[a][x]["e_cyc"]))
    w = float(rows[b][worst]["e_cyc"]) / float(rows[a][worst]["e_cyc"]) - 1
    best = min(files, key=lambda x: float(rows[b][x]["e_cyc"]) / float(rows[a][x]["e_cyc"]))
    bb = float(rows[b][best]["e_cyc"]) / float(rows[a][best]["e_cyc"]) - 1
    out.append(f"enc file max {100 * w:+.1f}% ({worst.split('/')[-1][:22]}), min {100 * bb:+.1f}%")
    out.append("bytes same" if same else "BYTES DIFFER")
    print("  ".join(out))
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    cmp(f"p4j-r6fix-{p}", f"p4j-en-{p}", p)
cmp("p4j-en-lite", "p4j-en-aa-lite", "A/A lite")
