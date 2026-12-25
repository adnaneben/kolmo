#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4): new file, not Codex code. Markdown table of mem4.sh rows: per input and thread count,
# encode / decode peak MiB of codec 18, then of each build and policy; a P4J cell is marked * when it is above
# codec 18's at the same thread count (encode or decode).   memtable.py MEM.tsv
import sys, collections
R = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])][1:]
cells = collections.OrderedDict()
cols = []
for inp, b, p, t, out, e, d, rt in R:
    k = "c18" if b == "c18" else f"{b} p{p}"
    if k not in cols: cols.append(k)
    cells.setdefault((inp, t), {})[k] = (float(e), float(d), int(out), rt)
print("| input | threads | " + " | ".join(cols) + " |")
print("|---|---:|" + "---|" * len(cols))
for (inp, t), v in cells.items():
    ce, cd = v["c18"][0], v["c18"][1]
    row = []
    for k in cols:
        e, d, out, rt = v[k]
        mark = "" if k == "c18" or (e <= ce and d <= cd) else " *"
        row.append(f"{e:.0f} / {d:.0f}{mark}" + ("" if rt == "ok" else " RT-FAIL"))
    print(f"| {inp[:24]} | {t} | " + " | ".join(row) + " |")
