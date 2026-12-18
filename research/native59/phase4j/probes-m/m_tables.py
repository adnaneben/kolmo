#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane M): new file, not codec code. Tables of lanes/M.md from bench.py rows.
"""m_tables.py ROWS[,ROWS...] PANEL_QUICK PANEL_REST CODEC...: per panel (all, the 18 small, the 12 larger files):
output bytes, encode and decode cycles per input byte (sum of cycles / sum of input bytes), largest decoder peak;
then per file of the larger panel the decoder peak (MiB) and decode cycles per byte of every codec."""
import sys
COLS = "family kind file codec in out rt e_instr e_cyc e_mem e_cpu e_wall d_instr d_cyc d_mem d_cpu d_wall".split()
rows, pq, pr, codecs = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
R = {}
for one in rows.split(","):
    for l in list(open(one))[1:]:
        r = dict(zip(COLS, l.rstrip("\n").split("\t")))
        R[(r["codec"], r["file"])] = r
def files(p): return [l.rstrip("\n").split("\t")[3] for l in open(p) if l.strip() and not l.startswith("#")]
Q, L = files(pq), files(pr)
panels = [("all 30", Q + L), ("18 small", Q), ("12 larger", L)]
print("| codec | panel | files ok | output bytes | enc cyc/B | dec cyc/B | max dec peak MiB |")
print("|---|---|---:|---:|---:|---:|---:|")
for c in codecs:
    for name, fs in panels:
        rs = [R.get((c, f)) for f in fs]
        ok = [r for r in rs if r and r["rt"] == "ok"]
        n = sum(int(r["in"]) for r in ok)
        if not n: continue
        print(f"| {c} | {name} | {len(ok)}/{len(fs)} | {sum(int(r['out']) for r in ok):,} | "
              f"{sum(float(r['e_cyc']) for r in ok)/n:.2f} | {sum(float(r['d_cyc']) for r in ok)/n:.2f} | "
              f"{max(float(r['d_mem']) for r in ok)/1048576:.1f} |")
print()
print("| file (12 larger) | " + " | ".join(f"{c} dec MiB / cyc/B" for c in codecs) + " |")
print("|---|" + "---|" * len(codecs))
for f in L:
    cells = []
    for c in codecs:
        r = R.get((c, f))
        cells.append(f"{float(r['d_mem'])/1048576:.1f} / {float(r['d_cyc'])/int(r['in']):.1f}" if r and r["rt"] == "ok" else "-")
    print(f"| {f.rsplit('/', 1)[-1][:34]} | " + " | ".join(cells) + " |")
