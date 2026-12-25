#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code. The stacking table of the integration (ROUND5.md section 5):
# from one bench.py session (rows of bench/rows-p4j-r5-stack.tsv, arms alternated file by file by
# probes-v/bench_alt.sh), per preset (lite, mix, fast) the totals over the 30 panel files of p4j-sf, +V (p4j-r5-s1),
# +W (-s2), +U (-s3) and +T (p4j-r5): output bytes, encode and decode cycles per input byte and Mc, the largest peak
# footprint (encode, decode), and the change against p4j-sf; then the A/A arms and codec 18 (F1: fast against codec
# 18, with and without corpus-grp3.bzip2.zip). Development rows, not timing.
#   python3 -I stack.py ROWS.tsv
import sys, collections
COLS = "family kind file codec in out rt e_instr e_cyc e_mem e_cpu e_wall d_instr d_cyc d_mem d_cpu d_wall".split()
R = collections.defaultdict(dict)
for l in list(open(sys.argv[1]))[1:]:
    c = l.rstrip("\n").split("\t"); r = dict(zip(COLS, c)); R[r["codec"]][r["file"]] = r
def tot(name, skip=()):
    rs = [r for f, r in R[name].items() if not any(s in f for s in skip)]
    assert all(r["rt"] == "ok" for r in rs), name
    i = sum(int(r["in"]) for r in rs)
    return dict(n=len(rs), i=i, z=sum(int(r["out"]) for r in rs), ec=sum(int(r["e_cyc"]) for r in rs),
                dc=sum(int(r["d_cyc"]) for r in rs), em=max(int(r["e_mem"]) for r in rs) / 2**20,
                dm=max(int(r["d_mem"]) for r in rs) / 2**20)
STEPS = [("p4j-sf", "p4j-sf-%s"), ("+V", "p4j-r5-s1-%s"), ("+W", "p4j-r5-s2-%s"), ("+U", "p4j-r5-s3-%s"), ("+T = p4j-r5", "p4j-r5-%s")]
print("| preset | build | files | out bytes | enc c/B | dec c/B | enc Mc | dec Mc | enc vs sf | dec vs sf | enc step | dec step | enc peak MiB | dec peak MiB |")
print("|---|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|")
for p in ("lite", "mix", "fast"):
    base = prev = None
    for label, fmt in STEPS:
        t = tot(fmt % p)
        if base is None: base = prev = t
        pc = lambda a, b: "%+.2f%%" % ((a / b - 1) * 100)
        print("| %s | %s | %d | %s | %.2f | %.2f | %s | %s | %s | %s | %s | %s | %.1f | %.1f |" % (
            p, label, t["n"], format(t["z"], ","), t["ec"] / t["i"], t["dc"] / t["i"], format(t["ec"] // 10**6, ","),
            format(t["dc"] // 10**6, ","), pc(t["ec"], base["ec"]), pc(t["dc"], base["dc"]), pc(t["ec"], prev["ec"]),
            pc(t["dc"], prev["dc"]), t["em"], t["dm"]))
        prev = t
print()
for a, b in (("p4j-sf-lite", "p4j-sf-lite-aa-r5"), ("p4j-sf-fast", "p4j-sf-fast-aa-r5")):
    x, y = tot(a), tot(b)
    print("A/A %s: enc %+.2f%%, dec %+.2f%% (same binary twice)" % (a, (y["ec"] / x["ec"] - 1) * 100, (y["dc"] / x["dc"] - 1) * 100))
print()
for skip, lab in (((), "all 30 files"), (("corpus-grp3.bzip2.zip",), "without corpus-grp3.bzip2.zip")):
    c = tot("c18", skip)
    for n in ("p4j-sf-fast", "p4j-r5-fast", "p4j-r5-mix", "p4j-r5-lite"):
        t = tot(n, skip)
        print("F1 %s: %-12s enc %.2f dec %.2f c/B, bytes %s | c18 enc %.2f dec %.2f, bytes %s | dec %+.2f%%, enc %+.2f%% vs c18" % (
            lab, n, t["ec"] / t["i"], t["dc"] / t["i"], format(t["z"], ","), c["ec"] / c["i"], c["dc"] / c["i"],
            format(c["z"], ","), (t["dc"] / c["dc"] - 1) * 100, (t["ec"] / c["ec"] - 1) * 100))
