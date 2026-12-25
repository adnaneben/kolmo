#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): lane D1's probes-d1/benchsum_d1.py with DW's arms: per preset p4j-dw against the
# base p4j-r6fix, the A/A arm (p4j-r6fix-aa, the base under a second name) against p4j-r6fix, and c18 for
# reference: bytes, decode (and encode) cycles per input byte over the 30 files and over 29 (without
# corpus-grp3.bzip2.zip), instructions, largest peaks. NEW=name changes the arm compared (default p4j-dw).
#   python3 -I benchsum_dw.py ROWS.tsv...
import os, sys
NEW = os.environ.get("NEW", "p4j-dw")
rows = []
for f in sys.argv[1:]:
    rr = [l.rstrip("\n").split("\t") for l in open(f)]
    hd = rr[0]; rows += [dict(zip(hd, r)) for r in rr[1:] if r != hd]
SKIP = "corpus-grp3.bzip2.zip"
def sel(codec, f29=False): return [r for r in rows if r["codec"] == codec and r["rt"] == "ok" and not (f29 and r["file"].endswith(SKIP))]
def cpb(codec, k, f29=False):
    rs = sel(codec, f29)
    return sum(int(r[k]) for r in rs) / max(1, sum(int(r["in"]) for r in rs))
def tot(codec, k): return sum(int(r[k]) for r in sel(codec))
def mx(codec, k): return max(int(r[k]) for r in sel(codec))
pc = lambda a, b: 100.0 * (a - b) / b
codecs = sorted({r["codec"] for r in rows})
print("| preset | bytes dw = base | dec c/B base -> dw (change) | A/A dec | 29 files dec c/B base -> dw | dec instr change | A/A dec instr | enc c/B change (A/A) | dec peak MiB base -> dw |")
print("|---|---|---|---|---|---|---|---|---|")
for p in ("runs", "lite", "mix", "fast", "strong", "auto"):
    b, d, aa = "p4j-r6fix-" + p, NEW + "-" + p, "p4j-r6fix-aa-" + p
    if b not in codecs or d not in codecs: continue
    same = tot(b, "out") == tot(d, "out") == (tot(aa, "out") if aa in codecs else tot(b, "out"))
    print("| %s | %d%s | %.2f -> %.2f (%+.2f%%) | %s | %.2f -> %.2f (%+.2f%%) | %+.3f%% | %s | %+.2f%% (%s) | %.1f -> %.1f |" % (
        p, tot(d, "out"), "" if same else " (DIFFERENT)",
        cpb(b, "d_cyc"), cpb(d, "d_cyc"), pc(cpb(d, "d_cyc"), cpb(b, "d_cyc")),
        "%+.2f%%" % pc(cpb(aa, "d_cyc"), cpb(b, "d_cyc")) if aa in codecs else "-",
        cpb(b, "d_cyc", True), cpb(d, "d_cyc", True), pc(cpb(d, "d_cyc", True), cpb(b, "d_cyc", True)),
        pc(tot(d, "d_instr"), tot(b, "d_instr")),
        "%+.3f%%" % pc(tot(aa, "d_instr"), tot(b, "d_instr")) if aa in codecs else "-",
        pc(cpb(d, "e_cyc"), cpb(b, "e_cyc")),
        "%+.2f%%" % pc(cpb(aa, "e_cyc"), cpb(b, "e_cyc")) if aa in codecs else "-",
        mx(b, "d_mem") / 2**20, mx(d, "d_mem") / 2**20))
for c in ("c18",):
    if c in codecs:
        print("%s: dec %.2f c/B (29 files %.2f), enc %.2f c/B, bytes %d" % (c, cpb(c, "d_cyc"), cpb(c, "d_cyc", True), cpb(c, "e_cyc"), tot(c, "out")))
print("rows per codec:", {c: len(sel(c)) for c in codecs})
