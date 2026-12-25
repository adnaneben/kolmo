#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, analysis only. Scores the codec's own decisions (probes-r6fix/guard3.c
# output, GUARD tsv) against logs/oracle3.tsv (keep = p4j-sf's frame, split = p4j-r5's), per set, with the brief's
# targets: total <= min(rf, r6) + 0.05%; no split costing > 3% (panel webster excepted); where the split is not smaller
# by more than 2%, its instructions within +5% of keep's (1T and 4T, encode and decode).
#   python3 -I eval5.py GUARD [-v]
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
V = "-v" in sys.argv
O = {}
for l in open(HERE + "/logs/oracle3.tsv"):
    c = l.rstrip("\n").split("\t")
    O.setdefault((c[0], c[1]), {})[int(c[3])] = (list(map(int, c[4:9])), list(map(int, c[9:14])), c[14], c[15])
sets = {}
for l in open(sys.argv[1]):
    c = l.rstrip("\n").split("\t")
    k = (c[0], c[1])
    if k not in O or len(c) < 17: continue
    count, lanel, ms = int(c[2]), int(c[3]), float(c[-1])
    (sf, r5, rfd, r6d) = O[k][1]
    r = r5[0] / sf[0] - 1
    split = count == 2
    S = sets.setdefault(c[0], dict(n=0, sf=0, rf=0, r6=0, new=0, ns=0, miss=[], fk=[], ms=0.0, r8=0))
    S["n"] += 1; S["sf"] += sf[0]; S["ms"] += ms
    S["rf"] += r5[0] if rfd != "keep" else sf[0]
    S["r6"] += r5[0] if r6d != "keep" else sf[0]
    S["new"] += r5[0] if split else sf[0]
    S["r8"] += c[10] == "1"
    ins = [(O[k][t][1][1] / O[k][t][0][1] - 1, O[k][t][1][2] / O[k][t][0][2] - 1) for t in (1, 4)]
    badins = r > -0.02 and any(x > 0.05 for p in ins for x in p)
    if split and lanel == 1:
        S["ns"] += 1
        if (r > 0.03 or badins) and c[1] != "panel:webster": S["miss"].append("%s %+.2f%%%s" % (c[1], 100 * r, " INS" if badins else ""))
    if not split and r < -0.005: S["fk"].append("%s %+.2f%%" % (c[1], 100 * r))
    if V: print("%-5s %-36s r=%+7.2f%% %s %s" % (c[0], c[1][:36], 100 * r, "SPLIT" if split else "keep ", "\t".join(c[4:])))
for s, S in sorted(sets.items()):
    lim = min(S["rf"], S["r6"]) * 1.0005
    print("%-5s n=%3d splits=%3d new %+.3f%% rf %+.3f%% r6 %+.3f%% (limit %+.3f%%) %s misses=%d FK=%d rule8keeps=%d guard ms total %.0f" % (
          s, S["n"], S["ns"], 100 * (S["new"] / S["sf"] - 1), 100 * (S["rf"] / S["sf"] - 1), 100 * (S["r6"] / S["sf"] - 1),
          100 * (lim / S["sf"] - 1), "OK" if S["new"] <= lim else "OVER", len(S["miss"]), len(S["fk"]), S["r8"], S["ms"]))
    for m in S["miss"]: print("    MISS", m)
    if V:
        for m in S["fk"]: print("    FK", m)
