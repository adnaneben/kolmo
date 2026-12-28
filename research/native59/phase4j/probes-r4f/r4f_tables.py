# CLAUDE 2026-12-18 (lane R4F): new file, tables only. Cycles per input byte (encode and decode) and bytes of each
# codec in bench/rows-p4j-r4f.tsv, on the 18 small files (panel-quick), the 12 larger (panel-rest) and all 30, plus
# the ratio new/old for each pair (p4j-r4f-X against p4j-r4-X) and the A/A pairs; and the per-file encode ratio of
# the pairs on the two files lane P's P1 was written for.
#   python3 -I r4f_tables.py [ROWS.tsv]
import csv, sys
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/"
rows = list(csv.DictReader(open(sys.argv[1] if len(sys.argv) > 1 else B + "rows-p4j-r4f.tsv"), delimiter="\t"))
quick = {l.split("\t")[3].strip() for l in open(B + "panel-quick.tsv") if l.strip()}
rest = {l.split("\t")[3].strip() for l in open(B + "panel-rest.tsv") if l.strip()}
codecs = list(dict.fromkeys(r["codec"] for r in rows))
by = {(r["codec"], r["file"]): r for r in rows}


def tot(c, files):
    rs = [by[(c, f)] for f in files if (c, f) in by]
    if len(rs) != len(files): return None
    n = sum(int(r["in"]) for r in rs)
    return (sum(int(r["out"]) for r in rs), sum(int(r["e_cyc"]) for r in rs) / n, sum(int(r["d_cyc"]) for r in rs) / n,
            all(r["rt"] == "ok" for r in rs))


panels = (("18 small", quick), ("12 larger", rest), ("all 30", quick | rest))
print("| codec | " + " | ".join(f"{p} bytes | {p} enc c/B | {p} dec c/B" for p, _ in panels) + " | rt |")
print("|---|" + "---:|" * 9 + "---|")
for c in codecs:
    t = [tot(c, fs) for _, fs in panels]
    if None in t: continue
    print(f"| {c} | " + " | ".join(f"{x[0]:,} | {x[1]:.2f} | {x[2]:.2f}" for x in t) + f" | {'ok' if all(x[3] for x in t) else 'FAIL'} |")
pairs = [(f"p4j-r4-{p}", f"p4j-r4f-{p}") for p in ("lite", "mix", "fast")]
pairs += [("p4j-r4f-mix", "p4j-r4f-mix-aa"), ("p4j-r4-mix", "p4j-r4-mix-aa2"), ("c18", "c18-aa2")]
print("\n| old | new | " + " | ".join(f"{p} bytes / enc / dec" for p, _ in panels) + " |")
print("|---|---|" + "---|" * 3)
for a, b in pairs:
    cells = []
    for _, fs in panels:
        x, y = tot(a, fs), tot(b, fs)
        if x is None or y is None: cells.append("-"); continue
        cells.append(f"{y[0] - x[0]:+,} / {100 * (y[1] / x[1] - 1):+.2f}% / {100 * (y[2] / x[2] - 1):+.2f}%")
    print(f"| {a} | {b} | " + " | ".join(cells) + " |")
print("\nper file, encode cycles new/old (users_noindex_16k.db, AppleGothic), and the largest and smallest ratio:")
for a, b in pairs:
    rat = {f: int(by[(b, f)]["e_cyc"]) / int(by[(a, f)]["e_cyc"]) for f in quick | rest if (a, f) in by and (b, f) in by}
    if not rat: continue
    sel = [f for f in rat if "users_noindex" in f or "AppleGothic" in f]
    print(f"{a} -> {b}: " + ", ".join(f"{f.split('/')[-1][:24]} {rat[f]:.3f}" for f in sel) +
          f"; range {min(rat.values()):.3f}-{max(rat.values()):.3f}")
