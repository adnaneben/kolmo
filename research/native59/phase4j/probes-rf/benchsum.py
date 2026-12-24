#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, not Codex code. Totals of lane RF's bench rows (bench/rows-p4j-rf.tsv):
# per preset, p4j-r5 against p4j-rf (and the A/A arms against p4j-r5): bytes, encode / decode cycles and instructions
# (sums over the 30 files), largest encoder / decoder peak footprint; then the three files of 32-64 MiB (the only ones
# the guard runs on) for lite.
#   python3 -I benchsum.py ROWS.tsv
import sys
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])]
hd = rows[0]; rows = [dict(zip(hd, r)) for r in rows[1:]]
def tot(codec, k):
    return sum(int(r[k]) for r in rows if r["codec"] == codec)
def mx(codec, k):
    return max(int(r[k]) for r in rows if r["codec"] == codec)
pc = lambda a, b: 100.0 * (a - b) / b
print("| preset | bytes r5 = rf | enc Mcyc r5 / rf (change) | dec Mcyc r5 / rf (change) | enc Minstr change | dec Minstr change | A/A enc / dec | peaks enc / dec MiB r5 -> rf |")
print("|---|---|---|---|---|---|---|---|")
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    a, b = "p4j-r5-" + p, "p4j-rf-" + p
    aa = "p4j-r5-%s-aa-rf" % p
    same = tot(a, "out") == tot(b, "out")
    aas = "-"
    if any(r["codec"] == aa for r in rows):
        aas = "%+.2f%% / %+.2f%%" % (pc(tot(aa, "e_cyc"), tot(a, "e_cyc")), pc(tot(aa, "d_cyc"), tot(a, "d_cyc")))
    print("| %s | %d%s | %.0f / %.0f (%+.2f%%) | %.0f / %.0f (%+.2f%%) | %+.2f%% | %+.2f%% | %s | %.1f / %.1f -> %.1f / %.1f |" % (
        p, tot(b, "out"), "" if same else " (DIFFERENT)", tot(a, "e_cyc") / 1e6, tot(b, "e_cyc") / 1e6,
        pc(tot(b, "e_cyc"), tot(a, "e_cyc")), tot(a, "d_cyc") / 1e6, tot(b, "d_cyc") / 1e6, pc(tot(b, "d_cyc"), tot(a, "d_cyc")),
        pc(tot(b, "e_instr"), tot(a, "e_instr")), pc(tot(b, "d_instr"), tot(a, "d_instr")), aas,
        mx(a, "e_mem") / 2**20, mx(a, "d_mem") / 2**20, mx(b, "e_mem") / 2**20, mx(b, "d_mem") / 2**20))
print()
print("lite, files of 32-64 MiB: file, encode instructions r5 -> rf (difference), encode cycles r5 -> rf, A/A cycles")
for f in sorted({r["file"] for r in rows}):
    rr = {r["codec"]: r for r in rows if r["file"] == f}
    if not (32 << 20) < int(rr["p4j-rf-lite"]["in"]) <= (64 << 20): continue
    a, b, c = rr["p4j-r5-lite"], rr["p4j-rf-lite"], rr["p4j-r5-lite-aa-rf"]
    print("  %s: instr %d -> %d (%+d, %+.2f%%), cycles %d -> %d (%+.2f%%), A/A %+.2f%%, frame bytes %s" % (
        f.split("/")[-1], int(a["e_instr"]), int(b["e_instr"]), int(b["e_instr"]) - int(a["e_instr"]),
        pc(int(b["e_instr"]), int(a["e_instr"])), int(a["e_cyc"]), int(b["e_cyc"]), pc(int(b["e_cyc"]), int(a["e_cyc"])),
        pc(int(c["e_cyc"]), int(a["e_cyc"])), "same" if a["out"] == b["out"] else "DIFFERENT"))
other = [f for f in {r["file"] for r in rows} if int([r for r in rows if r["file"] == f][0]["in"]) <= (32 << 20)]
ea = sum(int(r["e_cyc"]) for r in rows if r["codec"] == "p4j-r5-lite" and r["file"] in other)
eb = sum(int(r["e_cyc"]) for r in rows if r["codec"] == "p4j-rf-lite" and r["file"] in other)
ec = sum(int(r["e_cyc"]) for r in rows if r["codec"] == "p4j-r5-lite-aa-rf" and r["file"] in other)
print("lite encode cycles on the other %d files (same code path): r5 %.0f M, rf %.0f M (%+.2f%%), A/A %+.2f%%" % (
    len(other), ea / 1e6, eb / 1e6, pc(eb, ea), pc(ec, ea)))
