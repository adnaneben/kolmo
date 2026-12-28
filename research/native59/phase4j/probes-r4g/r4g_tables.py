# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4G): new file, not Codex code. Tables of lanes/R4G.md from bench/rows-p4j-r4g.tsv: per codec
# and panel (all 30, 18 small = panel-quick, 12 larger = panel-rest) the output bytes and the encode / decode cycles
# per input byte (sums over the files), then the change of p4j-r4g-mix against p4j-r4f-mix and of the A/A pass, and
# the files whose bytes differ.
#   python3 -I r4g_tables.py
import csv, collections
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/"
quick = {l.split("\t")[3].strip() for l in open(B + "panel-quick.tsv") if l.strip()}
rows = list(csv.DictReader(open(B + "rows-p4j-r4g.tsv"), delimiter="\t"))
agg = collections.defaultdict(lambda: [0, 0, 0, 0, 0])
per = collections.defaultdict(dict)
bad = 0
for r in rows:
    if r["rt"] != "ok": bad += 1
    for panel in ("all", "small" if r["file"] in quick else "larger"):
        a = agg[(r["codec"], panel)]
        a[0] += int(r["in"]); a[1] += int(r["out"]); a[2] += int(r["e_cyc"]); a[3] += int(r["d_cyc"]); a[4] += 1
    per[r["file"]][r["codec"]] = int(r["out"])
print(f"rows {len(rows)}, round-trip failures {bad}")
print("codec\tpanel\tfiles\tbytes\tenc c/B\tdec c/B")
for (c, p), a in sorted(agg.items()):
    print(f"{c}\t{p}\t{a[4]}\t{a[1]}\t{a[2] / a[0]:.2f}\t{a[3] / a[0]:.2f}")
def ch(x, y, p):
    a, b = agg[(x, p)], agg[(y, p)]
    return f"enc {100 * (b[2] / a[2] - 1):+.2f}% dec {100 * (b[3] / a[3] - 1):+.2f}% bytes {100 * (b[1] / a[1] - 1):+.3f}%"
for p in ("all", "small", "larger"):
    print(f"{p}: r4g-mix vs r4f-mix {ch('p4j-r4f-mix', 'p4j-r4g-mix', p)}; A/A r4f-mix-aa vs r4f-mix {ch('p4j-r4f-mix', 'p4j-r4f-mix-aa', p)}")
diff = [f for f, d in per.items() if len(set(d.values())) > 1]
print("files with different bytes:", diff or "none")
