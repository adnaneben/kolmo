#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code. Summary of mem.py rows: per (file, policy, threads), the
# frames' identity against the first binary, encoder ru_maxrss (MiB) of every binary, and the instruction and cycle
# change against the first binary.   cmpq.py ROWS.tsv BIN1 BIN2 ...
import sys
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])]
hd = rows[0]; rows = rows[1:]
ix = {k: i for i, k in enumerate(hd)}
bins = sys.argv[2:]
d = {}
for r in rows:
    d.setdefault((r[0][:20], r[2], r[3], r[4]), {})[r[1]] = r
print("file policy T env | rss MiB " + " / ".join(bins) + " | ins %, cyc % vs " + bins[0] + " | frames")
tot = {b: [0, 0] for b in bins}
for k, v in d.items():
    if not all(b in v for b in bins): continue
    a = v[bins[0]]
    same = all(v[b][ix["sha"]] == a[ix["sha"]] for b in bins)
    rss = " / ".join(f"{int(v[b][ix['e_rss']]) / 1048576:6.1f}" for b in bins)
    ch = []
    for b in bins[1:]:
        ins = int(v[b][ix["e_ins"]]) / int(a[ix["e_ins"]]) - 1
        cyc = (int(v[b][ix["e_cyc"]]) / int(a[ix["e_cyc"]]) - 1) if "e_cyc" in ix and a[ix["e_cyc"]] not in ("", "0") else 0
        ch.append(f"{ins:+.2%} {cyc:+.2%}")
    for b in bins:
        tot[b][0] += int(v[b][ix["e_ins"]]); tot[b][1] += int(v[b][ix["e_cyc"]]) if "e_cyc" in ix and v[b][ix["e_cyc"]] else 0
    print(f"{k[0]:20} {k[1]:>2} {k[2]} {k[3]} | {rss} | {' ; '.join(ch)} | {'SAME' if same else 'DIFF'}")
for b in bins[1:]:
    print(f"total {b}: ins {tot[b][0] / tot[bins[0]][0] - 1:+.3%} cyc {tot[b][1] / max(1, tot[bins[0]][1]) - 1:+.3%}")
