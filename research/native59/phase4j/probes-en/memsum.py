#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): new file, not Codex code. Memory of lane EN's bench.py rows (e_mem, d_mem: bench.py's
# peak columns), maximum over the sessions given, p4j-r6fix against p4j-en per policy: the panel maximum and the files
# whose peak is higher.
#   python3 -I memsum.py ROWS.tsv...
import sys, csv
M = {}
for f in sys.argv[1:]:
    for r in csv.DictReader(open(f), delimiter="\t"):
        k = (r["codec"], r["file"].split("/")[-1])
        o = M.get(k, (0, 0))
        M[k] = (max(o[0], int(r["e_mem"])), max(o[1], int(r["d_mem"])))
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    a = {x: v for (c, x), v in M.items() if c == f"p4j-r6fix-{p}"}
    b = {x: v for (c, x), v in M.items() if c == f"p4j-en-{p}"}
    hi = [b[x][0] - a[x][0] for x in a if b[x][0] > a[x][0]]
    print(f"{p:<7} max enc MiB {max(v[0] for v in a.values()) / 2**20:6.1f} -> {max(v[0] for v in b.values()) / 2**20:6.1f}"
          f"  dec {max(v[1] for v in a.values()) / 2**20:6.1f} -> {max(v[1] for v in b.values()) / 2**20:6.1f}"
          f"  enc files higher {len(hi)}, largest +{max(hi, default=0) / 1024:.0f} KiB")
