#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code. Per-file peak footprint (bench.py's e_mem / d_mem, one run,
# the median-cycle one of BENCH_REPS) of p4j-r5 against p4j-sf for lite, mix and fast: every file whose peak moved by
# more than 0.1 MiB, and the per-file cycle changes of lite's two changed files. Development rows.
#   python3 -I filepeaks.py ROWS.tsv
import sys, collections, os
COLS = "family kind file codec in out rt e_instr e_cyc e_mem e_cpu e_wall d_instr d_cyc d_mem d_cpu d_wall".split()
R = collections.defaultdict(dict)
for l in list(open(sys.argv[1]))[1:]:
    c = l.rstrip("\n").split("\t"); r = dict(zip(COLS, c)); R[r["codec"]][r["file"]] = r
M = 2 ** 20
for p in ("lite", "mix", "fast"):
    a, b = R["p4j-sf-" + p], R["p4j-r5-" + p]
    up = []; down = 0
    for f in sorted(a, key=lambda f: int(a[f]["in"])):
        for k in ("e_mem", "d_mem"):
            d = (int(b[f][k]) - int(a[f][k])) / M
            if d > 0.1: up.append("%s %s %+.2f MiB (%.2f -> %.2f)" % (os.path.basename(f)[:34], k[0], d, int(a[f][k]) / M, int(b[f][k]) / M))
            elif d < -0.1: down += 1
    print("%s: %d peaks lower by more than 0.1 MiB; higher by more than 0.1 MiB: %s" % (p, down, "; ".join(up) if up else "none"))
for f in R["p4j-sf-lite"]:
    a, b = R["p4j-sf-lite"][f], R["p4j-r5-lite"][f]
    if a["out"] != b["out"]:
        print("lite changed: %s bytes %s -> %s (%+.2f%%), enc Mc %.0f -> %.0f (%+.1f%%), dec Mc %.0f -> %.0f (%+.1f%%), enc peak %.1f -> %.1f, dec peak %.1f -> %.1f MiB" % (
            os.path.basename(f), a["out"], b["out"], (int(b["out"]) / int(a["out"]) - 1) * 100,
            int(a["e_cyc"]) / 1e6, int(b["e_cyc"]) / 1e6, (int(b["e_cyc"]) / int(a["e_cyc"]) - 1) * 100,
            int(a["d_cyc"]) / 1e6, int(b["d_cyc"]) / 1e6, (int(b["d_cyc"]) / int(a["d_cyc"]) - 1) * 100,
            int(a["e_mem"]) / M, int(b["e_mem"]) / M, int(a["d_mem"]) / M, int(b["d_mem"]) / M))
