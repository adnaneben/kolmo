#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file, not Codex code. Tables of lane SC's two 1T bench.py sessions (bench_sc.sh):
#   per preset: base p4j-r9 vs p4j-sc, encode and decode cycles per input byte (sum of cycles / sum of input bytes, as
#   R9-measure's ana.py), per session and the mean of the two, on 30 and 29 files (29 = without corpus-grp3.bzip2.zip,
#   decision 7); bytes equal check; A/A (p4j-r9-aa-fast vs p4j-r9-fast); same-session rebuilt base (p4j-sc-b0-fast);
#   F1 (fast vs c18) and F4 (lite vs bsc) twice: as measured (p4j-sc) and with SC's saving added back (= the base
#   p4j-r9 measured in the same session; decision 11); maximum ru_maxrss/footprint (bench.py e_mem/d_mem) per arm.
#   python3 sc_ana.py ROWS1.tsv ROWS2.tsv
import sys, csv
ZIP = "corpus-grp3.bzip2.zip"

def load(p):
    rows = list(csv.DictReader(open(p), delimiter="\t"))
    d = {}
    for r in rows:
        if r["rt"] != "ok":
            print("NOT OK", r["codec"], r["file"])
        d[(r["codec"], r["file"])] = r
    return d

def cpb(d, codec, key, skipzip=False):
    cyc = n = 0
    for (c, f), r in d.items():
        if c != codec or (skipzip and f.endswith(ZIP)): continue
        cyc += float(r[key]); n += int(r["in"])
    return cyc / n if n else float("nan")

def outb(d, codec, skipzip=False):
    return sum(int(r["out"]) for (c, f), r in d.items() if c == codec and not (skipzip and f.endswith(ZIP)))

def mem(d, codec, key):
    return max(int(r[key]) for (c, f), r in d.items() if c == codec) / 1048576

S = [load(p) for p in sys.argv[1:3]]
pc = lambda a, b: (a / b - 1) * 100
print("## Base p4j-r9 vs p4j-sc, 1T, c/B (session 1 / session 2 -> mean of the two changes)\n")
print("| preset | set | bytes equal | enc base | enc sc | enc change | dec base | dec sc | dec change |")
print("|---|---|---|---:|---:|---|---:|---:|---|")
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    for z, nm in ((False, "30"), (True, "29")):
        eq = all(outb(s, "p4j-r9-" + p, z) == outb(s, "p4j-sc-" + p, z) for s in S)
        cells = []
        for k in ("e_cyc", "d_cyc"):
            b = [cpb(s, "p4j-r9-" + p, k, z) for s in S]
            n = [cpb(s, "p4j-sc-" + p, k, z) for s in S]
            ch = [pc(n[i], b[i]) for i in range(2)]
            cells += ["%.2f" % (sum(b) / 2), "%.2f" % (sum(n) / 2), "**%+.2f%%** (%+.2f / %+.2f)" % (sum(ch) / 2, ch[0], ch[1])]
        print("| %s | %s | %s | %s |" % (p, nm, "yes" if eq else "NO", " | ".join(cells)))
print("\n## Controls (fast, 30 files; per session)\n")
for nm, a, b in (("A/A p4j-r9-aa vs p4j-r9", "p4j-r9-aa-fast", "p4j-r9-fast"),
                 ("rebuilt base p4j-sc-b0 vs p4j-r9", "p4j-sc-b0-fast", "p4j-r9-fast"),
                 ("p4j-sc vs rebuilt base p4j-sc-b0", "p4j-sc-fast", "p4j-sc-b0-fast")):
    for z, sn in ((False, "30"), (True, "29")):
        e = [pc(cpb(s, a, "e_cyc", z), cpb(s, b, "e_cyc", z)) for s in S]
        d = [pc(cpb(s, a, "d_cyc", z), cpb(s, b, "d_cyc", z)) for s in S]
        print("- %s (%s files): enc %+.2f / %+.2f (mean %+.2f%%), dec %+.2f / %+.2f (mean %+.2f%%)" % (nm, sn, e[0], e[1], sum(e) / 2, d[0], d[1], sum(d) / 2))
print("\n## Rivals, twice (decision 11): A = p4j-sc as measured, A' = p4j-r9 in the same session (SC's saving added back)\n")
print("| count | set | A enc | A' enc | rival enc | A vs rival (s1 / s2) | A' vs rival | A dec | A' dec | rival dec | A vs rival | A' vs rival |")
print("|---|---|---:|---:|---:|---|---|---:|---:|---:|---|---|")
for nm, a, r in (("F1 fast vs c18", "fast", "c18"), ("F4 lite vs bsc", "lite", "bsc"), ("mix vs c18", "mix", "c18")):
    for z, sn in ((False, "30"), (True, "29")):
        cells = []
        for k in ("e_cyc", "d_cyc"):
            A = [cpb(s, "p4j-sc-" + a, k, z) for s in S]
            A2 = [cpb(s, "p4j-r9-" + a, k, z) for s in S]
            R = [cpb(s, r, k, z) for s in S]
            c1 = [pc(A[i], R[i]) for i in range(2)]
            c2 = [pc(A2[i], R[i]) for i in range(2)]
            cells += ["%.2f" % (sum(A) / 2), "%.2f" % (sum(A2) / 2), "%.2f" % (sum(R) / 2),
                      "**%+.2f%%** (%+.2f / %+.2f)" % (sum(c1) / 2, c1[0], c1[1]), "%+.2f%% (%+.2f / %+.2f)" % (sum(c2) / 2, c2[0], c2[1])]
        print("| %s | %s | %s |" % (nm, sn, " | ".join(cells)))
print("\n## Peaks: maximum over the 30 files of bench.py's e_mem / d_mem (MiB), max of the two sessions\n")
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    b = [max(mem(s, "p4j-r9-" + p, k) for s in S) for k in ("e_mem", "d_mem")]
    n = [max(mem(s, "p4j-sc-" + p, k) for s in S) for k in ("e_mem", "d_mem")]
    print("- %s: enc %.2f -> %.2f (%+.0f KiB), dec %.2f -> %.2f (%+.0f KiB)" % (p, b[0], n[0], (n[0] - b[0]) * 1024, b[1], n[1], (n[1] - b[1]) * 1024))
for c in ("p4j-sc-b0-fast", "p4j-r9-aa-fast", "c18", "bsc"):
    print("- %s: enc %.2f, dec %.2f" % (c, max(mem(s, c, "e_mem") for s in S), max(mem(s, c, "d_mem") for s in S)))
