#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only. Scales each oracle's 4T wall ratio to p4j-r9 (same session,
# same files) onto the official p4j-timing-r9 sums (ROUND10.md section 1, judge's medians of $TR/rows.tsv): fast 4T
# 29 files 4,325.6 / 3,643.4 ms, 30 files 4,339.5 / 3,648.5; mix and lite 4T sums are not in section 1, so only fast
# is scaled. Codec 18 official 4T: 29 files 4,031.4 / 3,420.3, 30 files 4,314.9 / 3,825.6; "won" bar = 0.994 x c18.
#   python3 scale_sq.py BENCHDIR SESSION...   (SESSION = pw-p4j-sq-T4.tsv etc.; the last one is called "clean")
import os, sys
ZIP = "corpus-grp3.bzip2.zip"
def load(p):
    R = {}
    for l in list(open(p))[1:]:
        f = l.rstrip("\n").split("\t"); R[(f[1], os.path.basename(f[0]))] = (float(f[8]), float(f[15]))
    return R
D = sys.argv[1]; S = [(k, load(os.path.join(D, k))) for k in sys.argv[2:]]
off = {"29": (4325.6, 3643.4), "30": (4339.5, 3648.5)}
c18 = {"29": (4031.4, 3420.3), "30": (4314.9, 3825.6)}
print("| oracle (fast) | files | enc ratio to p4j-r9 per pass | dec ratio per pass | scaled official enc ms (x c18) [range] | scaled dec ms (x c18) [range] | bars enc / dec |")
print("|---|---|---|---|---|---|---|")
for arm in ("p4j-sq-o1m-fast", "p4j-sq-o1mK4-fast", "p4j-sq-o2m-fast"):
    for n in ("29", "30"):
        out = []
        for k, R in S:
            fs = [f for (c, f) in R if c == "c18" and (n == "30" or f != ZIP)]
            out.append([sum(R[(arm, f)][i] for f in fs) / sum(R[("p4j-r9-fast", f)][i] for f in fs) for i in (0, 1)])
        (oe, od), (ce, cd), cl = off[n], c18[n], out[-1]
        print("| %s | %s | %s | %s | %.0f (%.3f) [%.0f-%.0f] | %.0f (%.3f) [%.0f-%.0f] | %.1f / %.1f |" % (
            arm, n, " / ".join("%.4f" % x[0] for x in out), " / ".join("%.4f" % x[1] for x in out),
            oe * cl[0], oe * cl[0] / ce, oe * min(x[0] for x in out), oe * max(x[0] for x in out),
            od * cl[1], od * cl[1] / cd, od * min(x[1] for x in out), od * max(x[1] for x in out), 0.994 * ce, 0.994 * cd))
