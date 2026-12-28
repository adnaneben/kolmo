#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only. Tables of bytes_sq.py rows on the 30 panel files: per arm and
# policy (7-12) the total bytes against p4j-r9 (its bytes per file from R9-measure's bench rows, rows-p4j-r9-quiet-1.tsv:
# the same binary text, frames independent of the session), the margin to each preset's rival (lite: bsc; mix: bzip3;
# fast: bzip3 -b 128; strong and auto: bzip3 -b 128), encode and decode instructions per byte (1T, load-independent),
# 30- and 29-file (without corpus-grp3.bzip2.zip), the largest max RSS, every file whose bytes move by 0.1% or more, and
# the round-trip verdicts.
#   python3 b30ana_sq.py b30.tsv BASE_ROWS.tsv
import sys, collections
ZIP = "corpus-grp3.bzip2.zip"
POL = {"7": "runs", "8": "lite", "9": "mix", "10": "fast", "11": "strong", "12": "auto"}
RIV = {"lite": ("bsc", 78935358), "mix": ("bzip3", 77278574), "fast": ("bzip3 -b128", 76646467),
       "strong": ("bzip3 -b128", 76646467), "auto": ("bzip3 -b128", 76646467), "runs": ("-", 0)}
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1]) if l.strip()]
L = open(sys.argv[2]).read().split("\n"); h = L[0].split("\t")
base = {}
for l in L[1:]:
    if not l.strip(): continue
    r = dict(zip(h, l.split("\t")))
    if r["codec"].startswith("p4j-r9-") and not r["codec"].startswith("p4j-r9-aa"):
        base[(r["codec"][7:],r["file"].rsplit("/", 1)[-1])] = (int(r["out"]), int(r["e_instr"]), int(r["d_instr"]))
T = collections.defaultdict(list)
for s, nm, n, arm, p, z, ei, di, er, dr, rt in rows:
    T[(arm, POL[p])].append((nm, int(n), int(z), int(ei), int(di), int(er), int(dr), rt))
# CLAUDE 2026-12-27 (lane SQ): bench.py's instruction counts include the shell that bench.py starts; when b30.tsv has an
# arm "r9" (bench/bin/p4j-r9 measured by bytes_sq.py itself), its bytes and instructions are the base instead.
for (arm, pr), v in list(T.items()):
    if arm == "r9":
        for x in v:
            assert base[(pr, x[0])][0] == x[2], ("r9 bytes differ from R9-measure's", pr, x[0])
            base[(pr, x[0])] = (x[2], x[3], x[4])
print("| arm | preset | files | rt | bytes (30) | vs p4j-r9 | rival margin (r9 -> arm) | 29-file bytes vs r9 | enc i/B r9 -> arm | dec i/B r9 -> arm | max RSS enc / dec MiB |")
print("|---|---|---:|---|---:|---:|---|---:|---|---|---|")
moved = []
for (arm, pr), v in sorted(T.items(), key=lambda kv: (kv[0][0], list(POL.values()).index(kv[0][1]))):
    ok = all(x[7] == "ok" for x in v)
    n = sum(x[1] for x in v); z = sum(x[2] for x in v)
    zb = sum(base[(pr, x[0])][0] for x in v)
    z29 = sum(x[2] for x in v if x[0] != ZIP); zb29 = sum(base[(pr, x[0])][0] for x in v if x[0] != ZIP)
    eb = sum(base[(pr, x[0])][1] for x in v) / n; db = sum(base[(pr, x[0])][2] for x in v) / n
    ea = sum(x[3] for x in v) / n; da = sum(x[4] for x in v) / n
    rn, rb = RIV[pr]
    mg = "-" if not rb else "%+.3f%% -> %+.3f%% (%s B ahead)" % (100 * (zb / rb - 1), 100 * (z / rb - 1), format(rb - z, ","))
    print("| %s | %s | %d | %s | %s | %+d (%+.3f%%) | %s | %+d | %.1f -> %.1f (%+.2f%%) | %.1f -> %.1f (%+.2f%%) | %.1f / %.1f |" % (
        arm, pr, len(v), "ok" if ok else "FAIL", format(z, ","), z - zb, 100 * (z / zb - 1), mg, z29 - zb29, eb, ea, 100 * (ea / eb - 1),
        db, da, 100 * (da / db - 1), max(x[5] for x in v) / 2 ** 20, max(x[6] for x in v) / 2 ** 20))
    for x in v:
        b = base[(pr, x[0])][0]
        if abs(x[2] - b) >= 0.001 * b:
            moved.append("%s %s %s %+d (%+.2f%%)" % (arm, pr, x[0][:30], x[2] - b, 100 * (x[2] / b - 1)))
print("\nFiles whose bytes move by 0.1% or more against p4j-r9:\n")
for m in moved: print("- " + m)
