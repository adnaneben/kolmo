#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): new file, test only. Summary of probes-hw/pw_hw.py rows: per codec the sums of the
# median encode and decode walls over the 30 files and the 29 without corpus-grp3.bzip2.zip, the change against
# p4j-r8-fast and c18; and the decoder peaks (ru_maxrss and footprint, max of 3) of p4j-hw-fast per file against the
# same-session rebuild p4j-hw-base-fast and p4j-r8-fast (files where p4j-hw's peak is higher are listed).
#   pwsum_hw.py ROWS.tsv...
import sys, collections
W = collections.defaultdict(dict)
for path in sys.argv[1:]:
    lines = [l.rstrip("\n").split("\t") for l in open(path)]
    h = lines[0]
    for r in lines[1:]:
        x = dict(zip(h, r))
        W[(path, x["codec"])][x["file"].rsplit("/", 1)[-1]] = x
for path in sys.argv[1:]:
    print("==", path)
    cs = [c for (p, c) in W if p == path]
    base = W[(path, "p4j-r8-fast")]
    for c in cs:
        d = W[(path, c)]
        for k, sel in (("30", lambda f: True), ("29", lambda f: f != "corpus-grp3.bzip2.zip")):
            fs = [f for f in base if sel(f) and f in d]
            e = sum(float(d[f]["e_med"]) for f in fs); dd = sum(float(d[f]["d_med"]) for f in fs)
            e0 = sum(float(base[f]["e_med"]) for f in fs); d0 = sum(float(base[f]["d_med"]) for f in fs)
            cd = W.get((path, "c18"), {})
            dc = sum(float(cd[f]["d_med"]) for f in fs if f in cd) if cd else 0
            ec = sum(float(cd[f]["e_med"]) for f in fs if f in cd) if cd else 0
            print("  %-18s %s files: enc %.3f s %+.2f%% (vs c18 %+.2f%%), dec %.3f s %+.2f%% (vs c18 %+.2f%%)" % (
                c, k, e, 100 * (e / e0 - 1), 100 * (e / ec - 1) if ec else 0, dd, 100 * (dd / d0 - 1), 100 * (dd / dc - 1) if dc else 0))
    hw, hb = W.get((path, "p4j-hw-fast"), {}), W.get((path, "p4j-hw-base-fast"), {})
    up = []
    for f in hw:
        for col in ("d_rss", "d_fp"):
            a, b, r = int(hw[f][col]), int(hb[f][col]), int(base[f][col])
            if a > b or a > r: up.append("%s %s hw %d base-rebuild %d r8 %d" % (f, col, a, b, r))
    mx = lambda d, col: max(int(v[col]) for v in d.values())
    print("  decoder peaks: hw d_rss max %d (base rebuild %d, r8 %d), d_fp max %d (%d, %d); files with hw higher: %d" % (
        mx(hw, "d_rss"), mx(hb, "d_rss"), mx(base, "d_rss"), mx(hw, "d_fp"), mx(hb, "d_fp"), mx(base, "d_fp"), len(up)))
    for u in up: print("    " + u)
