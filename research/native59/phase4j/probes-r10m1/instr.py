#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code. Instruction counts of lane M1's two bench.py sessions: per preset
# and direction, the change of instructions per input byte p4j-r10 -> p4j-r10m1 and of the A/A arm (p4j-r10-aa, a byte
# copy of p4j-r10: its change is the counter's own noise, page faults and the like), per session; then per file the
# change in instructions (m1 / A/A).
#   python3 -I instr.py ROWS1.tsv ROWS2.tsv
import sys, csv
S = [{(r["codec"], r["file"]): r for r in csv.DictReader(open(p), delimiter="\t")} for p in sys.argv[1:3]]


def pb(d, c, k):
    v = n = 0
    for (cc, f), r in d.items():
        if cc == c: v += float(r[k]); n += int(r["in"])
    return v / n


for p in ("lite", "fast"):
    for k in ("e_instr", "d_instr"):
        print("%s %s i/B change (session 1 | 2): %s" % (p, k, " | ".join(
            "m1 %+.4f, A/A %+.4f" % (pb(s, "p4j-r10m1-" + p, k) - pb(s, "p4j-r10-" + p, k),
                                     pb(s, "p4j-r10-aa-" + p, k) - pb(s, "p4j-r10-" + p, k)) for s in S)))
for p in ("lite", "fast"):
    print("\nper file, %s, instructions m1 - r10 / A/A - r10 (enc; dec), session 1 | 2:" % p)
    for f in sorted({f for c, f in S[0] if c == "p4j-r10m1-" + p}):
        cells = []
        for s in S:
            a, m, q = s[("p4j-r10-" + p, f)], s[("p4j-r10m1-" + p, f)], s[("p4j-r10-aa-" + p, f)]
            cells.append("%+d / %+d; %+d / %+d" % (int(m["e_instr"]) - int(a["e_instr"]), int(q["e_instr"]) - int(a["e_instr"]),
                                                  int(m["d_instr"]) - int(a["d_instr"]), int(q["d_instr"]) - int(a["d_instr"])))
        print("  %-40s %s" % (f.split("/")[-1][:40], " | ".join(cells)))
