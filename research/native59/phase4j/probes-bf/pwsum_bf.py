#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Summary of pw_bf.py rows: per preset the sum over the files of
# the median encode and decode walls (ms), p4j-bf against p4j-r7c and the A/A copy against p4j-bf; sizes equal; preset
# maxima of ru_maxrss (KiB) and the per-file ru_maxrss changes above 1 MiB.
#   pwsum_bf.py ROWS.tsv...
import sys, os, collections
for fn in sys.argv[1:]:
    rows = [l.rstrip("\n").split("\t") for l in open(fn)]
    h = rows[0]; R = collections.defaultdict(dict)
    for r in rows[1:]:
        d = dict(zip(h, r)); R[d["codec"]][d["file"]] = d
    print("== %s" % os.path.basename(fn))
    for p in ("lite", "mix", "fast"):
        a, b, c = R.get("p4j-r7c-" + p, {}), R.get("p4j-bf-" + p, {}), R.get("p4j-bf-aa-" + p, {})
        fs = sorted(set(a) & set(b) & set(c))
        if not fs: continue
        s = lambda d, k: sum(float(d[f][k]) for f in fs) * 1000
        same = all(a[f]["out"] == b[f]["out"] == c[f]["out"] for f in fs)
        mx = lambda d: max(int(d[f]["e_rss"]) for f in fs) // 1024
        big = [(os.path.basename(f), (int(b[f]["e_rss"]) - int(a[f]["e_rss"])) // 1024) for f in fs
               if abs(int(b[f]["e_rss"]) - int(a[f]["e_rss"])) > 1 << 20]
        print("%-5s %2d files enc %9.1f -> %9.1f ms %+6.2f%% (A/A %+6.2f%%)  dec %9.1f -> %9.1f ms %+6.2f%% (A/A %+6.2f%%)  %s  enc rss max %d -> %d KiB  >1MiB: %s" % (
            p, len(fs), s(a, "e_med"), s(b, "e_med"), 100 * (s(b, "e_med") / s(a, "e_med") - 1), 100 * (s(c, "e_med") / s(b, "e_med") - 1),
            s(a, "d_med"), s(b, "d_med"), 100 * (s(b, "d_med") / s(a, "d_med") - 1), 100 * (s(c, "d_med") / s(b, "d_med") - 1),
            "same" if same else "SIZES DIFFER", mx(a), mx(b), big or "none"))
