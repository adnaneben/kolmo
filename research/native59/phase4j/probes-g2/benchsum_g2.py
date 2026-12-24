#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, not Codex code; after probes-rf/benchsum.py (lane RF). Totals of lane G2's bench
# rows: per preset, p4j-g2 against the base p4j-r6p0 (and the A/A arms against p4j-r6p0): bytes, encode / decode cycles
# and instructions (sums over the 30 files), largest encoder / decoder peak footprint; lite also against p4j-r5; then
# the three files of 32-64 MiB (the only ones the guard can run on) for lite.
#   python3 -I benchsum_g2.py ROWS.tsv
import sys
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])]
hd = rows[0]; rows = [dict(zip(hd, r)) for r in rows[1:]]
def tot(codec, k): return sum(int(r[k]) for r in rows if r["codec"] == codec)
def mx(codec, k): return max(int(r[k]) for r in rows if r["codec"] == codec)
pc = lambda a, b: 100.0 * (a - b) / b
print("| preset | bytes base -> g2 | enc Mcyc base / g2 (change) | dec Mcyc base / g2 (change) | enc Minstr change | dec Minstr change | A/A enc / dec | peaks enc / dec MiB base -> g2 |")
print("|---|---|---|---|---|---|---|---|")
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    a, b, aa = "p4j-r6p0-" + p, "p4j-g2-" + p, "p4j-r6p0-%s-aa-g2" % p
    aas = "-"
    if any(r["codec"] == aa for r in rows):
        aas = "%+.2f%% / %+.2f%%" % (pc(tot(aa, "e_cyc"), tot(a, "e_cyc")), pc(tot(aa, "d_cyc"), tot(a, "d_cyc")))
    print("| %s | %d -> %d (%+.3f%%) | %.0f / %.0f (%+.2f%%) | %.0f / %.0f (%+.2f%%) | %+.2f%% | %+.2f%% | %s | %.1f / %.1f -> %.1f / %.1f |" % (
        p, tot(a, "out"), tot(b, "out"), pc(tot(b, "out"), tot(a, "out")), tot(a, "e_cyc") / 1e6, tot(b, "e_cyc") / 1e6,
        pc(tot(b, "e_cyc"), tot(a, "e_cyc")), tot(a, "d_cyc") / 1e6, tot(b, "d_cyc") / 1e6, pc(tot(b, "d_cyc"), tot(a, "d_cyc")),
        pc(tot(b, "e_instr"), tot(a, "e_instr")), pc(tot(b, "d_instr"), tot(a, "d_instr")), aas,
        mx(a, "e_mem") / 2**20, mx(a, "d_mem") / 2**20, mx(b, "e_mem") / 2**20, mx(b, "d_mem") / 2**20))
if any(r["codec"] == "p4j-r5-lite" for r in rows):
    a, b = "p4j-r5-lite", "p4j-g2-lite"
    print("\nlite against p4j-r5: bytes %+.3f%%, encode cycles %+.2f%%, encode instructions %+.2f%%, decode cycles %+.2f%%" % (
        pc(tot(b, "out"), tot(a, "out")), pc(tot(b, "e_cyc"), tot(a, "e_cyc")), pc(tot(b, "e_instr"), tot(a, "e_instr")),
        pc(tot(b, "d_cyc"), tot(a, "d_cyc"))))
print("\nlite, files of 32-64 MiB: encode instructions base -> g2 (difference), encode cycles, A/A cycles, frame")
for f in sorted({r["file"] for r in rows}):
    rr = {r["codec"]: r for r in rows if r["file"] == f}
    if "p4j-g2-lite" not in rr or not (32 << 20) < int(rr["p4j-g2-lite"]["in"]) <= (64 << 20): continue
    a, b, c = rr["p4j-r6p0-lite"], rr["p4j-g2-lite"], rr.get("p4j-r6p0-lite-aa-g2", rr["p4j-r6p0-lite"])
    print("  %s: instr %d -> %d (%+d, %+.2f%%), cycles %d -> %d (%+.2f%%), A/A %+.2f%%, frame bytes %s" % (
        f.split("/")[-1], int(a["e_instr"]), int(b["e_instr"]), int(b["e_instr"]) - int(a["e_instr"]),
        pc(int(b["e_instr"]), int(a["e_instr"])), int(a["e_cyc"]), int(b["e_cyc"]), pc(int(b["e_cyc"]), int(a["e_cyc"])),
        pc(int(c["e_cyc"]), int(a["e_cyc"])), "same" if a["out"] == b["out"] else "DIFFERENT"))
