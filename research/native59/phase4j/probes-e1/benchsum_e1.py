#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): lane P0's benchsum_p0.py with the arms of lane E1 (base p4j-r6p0, new p4j-e1, A/A p4j-r6p0-*-aa-e1). P0's text: totals of lane P0's bench rows: per preset p4j-rf against p4j-r6p0 and the A/A arm
# (p4j-rf again) against p4j-rf: bytes, encode / decode cycles and instructions (sums over the 30 files), largest peaks.
#   python3 -I benchsum_p0.py ROWS.tsv...
import sys
rows = []
for f in sys.argv[1:]:
    rr = [l.rstrip("\n").split("\t") for l in open(f)]
    hd = rr[0]; rows += [dict(zip(hd, r)) for r in rr[1:] if r != hd]
def tot(codec, k): return sum(int(r[k]) for r in rows if r["codec"] == codec)
def mx(codec, k): return max(int(r[k]) for r in rows if r["codec"] == codec)
def nfiles(codec): return len({r["file"] if "file" in r else r.get("path") for r in rows if r["codec"] == codec})
pc = lambda a, b: 100.0 * (a - b) / b
print("| preset | bytes r6p0 = e1 | enc Mcyc r6p0 / e1 (change) | A/A enc | dec Mcyc r6p0 / e1 (change) | A/A dec | enc instr change | dec instr change | A/A instr enc / dec | peaks enc / dec MiB r6p0 -> e1 |")
print("|---|---|---|---|---|---|---|---|---|---|")
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    a, b, aa = "p4j-r6p0-" + p, "p4j-e1-" + p, "p4j-r6p0-%s-aa-e1" % p
    same = tot(a, "out") == tot(b, "out") == tot(aa, "out")
    print("| %s | %d%s | %.0f / %.0f (%+.2f%%) | %+.2f%% | %.0f / %.0f (%+.2f%%) | %+.2f%% | %+.3f%% | %+.3f%% | %+.3f%% / %+.3f%% | %.1f / %.1f -> %.1f / %.1f |" % (
        p, tot(b, "out"), "" if same else " (DIFFERENT)",
        tot(a, "e_cyc") / 1e6, tot(b, "e_cyc") / 1e6, pc(tot(b, "e_cyc"), tot(a, "e_cyc")), pc(tot(aa, "e_cyc"), tot(a, "e_cyc")),
        tot(a, "d_cyc") / 1e6, tot(b, "d_cyc") / 1e6, pc(tot(b, "d_cyc"), tot(a, "d_cyc")), pc(tot(aa, "d_cyc"), tot(a, "d_cyc")),
        pc(tot(b, "e_instr"), tot(a, "e_instr")), pc(tot(b, "d_instr"), tot(a, "d_instr")),
        pc(tot(aa, "e_instr"), tot(a, "e_instr")), pc(tot(aa, "d_instr"), tot(a, "d_instr")),
        mx(a, "e_mem") / 2**20, mx(a, "d_mem") / 2**20, mx(b, "e_mem") / 2**20, mx(b, "d_mem") / 2**20))
print("rows per codec:", {c: sum(1 for r in rows if r["codec"] == c) for c in sorted({r["codec"] for r in rows})})
