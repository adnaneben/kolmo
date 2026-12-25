#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): per-file decode cycles of lane DW's bench rows: for each preset of PRESETS (lite fast),
# the base p4j-r6fix, p4j-dw and the A/A arm p4j-r6fix-aa, per file (median over the sessions given, Mc) and the
# total change in Mc (the brief's targets: lite -390 Mc, fast -335 Mc at one thread).
#   python3 -I perfile_dw.py ROWS.tsv...
import os, sys, statistics
rows = []
for f in sys.argv[1:]:
    rr = [l.rstrip("\n").split("\t") for l in open(f)]
    hd = rr[0]; rows += [dict(zip(hd, r)) for r in rr[1:] if r != hd]
NEW = os.environ.get("NEW", "p4j-dw")
for p in os.environ.get("PRESETS", "lite fast").split():
    arms = ("p4j-r6fix-" + p, NEW + "-" + p, "p4j-r6fix-aa-" + p)
    v = {}
    for r in rows:
        if r["codec"] in arms and r["rt"] == "ok": v.setdefault((r["file"], r["codec"]), []).append(int(r["d_cyc"]))
    files = sorted({k[0] for k in v})
    tb = tn = ta = 0
    print("## %s (Mc: base, dw, dw - base, A/A - base)" % p)
    for f in files:
        b, n, a = (statistics.median(v.get((f, c), [0])) / 1e6 for c in arms)
        tb += b; tn += n; ta += a
        print("%-44s %9.1f %9.1f %+8.1f %+8.1f" % (os.path.basename(f)[:44], b, n, n - b, a - b))
    print("%-44s %9.1f %9.1f %+8.1f %+8.1f (%+.2f%%, A/A %+.2f%%)" % ("TOTAL", tb, tn, tn - tb, ta - tb, 100 * (tn - tb) / tb, 100 * (ta - tb) / tb))
