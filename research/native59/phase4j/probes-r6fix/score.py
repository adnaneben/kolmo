#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, analysis only. Scores an r6fdiff.py log (MODE=full) per the brief's targets:
# per set, lite's total bytes of sf, rf, r6 and NEW (limit min(rf, r6) + 0.05%); inputs where NEW is > 3% above sf
# (unless sf splits: decision "both"); inputs where NEW's encode or decode instructions (1T, 4T) are > 5% above sf's
# while its frame is not > 2% smaller; checks (dec, thr, old) and the decisions of rf, r6 and NEW per input.
#   python3 -I score.py LOG [-v]
import sys
V = "-v" in sys.argv
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1]) if l.strip()]
tot = dict(sf=0, rf=0, r6=0, new=0)
bad, ins, fails, per = [], [], [], {}
for c in rows:
    if len(c) < 16: continue
    nm, t = c[1], int(c[3])
    b = dict(zip(("sf", "r5", "rf", "r6", "new"), map(int, c[8:13])))
    m = [list(map(int, c[16 + 4 * i:20 + 4 * i])) for i in range(5)] if len(c) >= 36 else None
    if c[13] != "ok" or c[14] != "ok" or "FAIL" in c[15] or c[4] == "OTHER": fails.append(nm + " t%d" % t)
    if t == 1:
        for k in tot: tot[k] += b[k]
        r = b["new"] / b["sf"] - 1
        if r > 0.03 and c[4] != "both": bad.append("%s %+.2f%%" % (nm, 100 * r))
        per[nm] = [c[4], c[5], c[6], r, b]
    if m and m[0][0] > 0:
        rr = b["new"] / b["sf"] - 1
        for j, what in ((0, "enc"), (1, "dec")):
            x = m[4][j] / m[0][j] - 1
            if x > 0.05 and rr > -0.02: ins.append("%s t%d %s %+.1f%% (bytes %+.2f%%)" % (nm, t, what, 100 * x, 100 * rr))
        per.setdefault(nm, [None] * 5).append((t, m))
lim = min(tot["rf"], tot["r6"]) * 1.0005
print("inputs %d: sf %d rf %+.3f%% r6 %+.3f%% new %+.3f%% (limit %+.3f%%) %s" % (
    len([1 for c in rows if len(c) >= 16 and c[3] == "1"]), tot["sf"], 100 * (tot["rf"] / tot["sf"] - 1),
    100 * (tot["r6"] / tot["sf"] - 1), 100 * (tot["new"] / tot["sf"] - 1), 100 * (lim / tot["sf"] - 1),
    "OK" if tot["new"] <= lim else "OVER"))
print("checks failed: %d %s" % (len(fails), " ".join(fails)))
print("over 3%% vs sf: %d %s" % (len(bad), "; ".join(bad)))
print("instructions > +5%% vs sf (not 2%% smaller): %d" % len(ins))
for x in ins: print("   ", x)
if V:
    for nm, p in sorted(per.items()):
        if p[0] is None: continue
        print("%-28s new=%-5s rf=%-5s r6=%-5s r=%+7.2f%%  sf %d r5 %d" % (nm, p[0], p[1], p[2], 100 * p[3], p[4]["sf"], p[4]["r5"]))
