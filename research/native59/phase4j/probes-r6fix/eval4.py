#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, analysis only. Evaluates candidate version-3 rules of lite's split guard on
# the tuning sets from cached signals (ana4.py's CACHE json), feat3.tsv (lane L's count, lane G2's rules 2 and 3) and
# oracle3.tsv (keep and split costs). Rule: keep one block when lane G2's rule 2 or 3 holds, when the trial modes of the
# whole and of a half differ (md), or when the signal VAR >= T; otherwise split.
#   python3 -I eval4.py CACHE VAR T [-v]       VAR T may repeat as VAR:T,VAR2:T2 (keep when any is reached)
import sys, os, json
HERE = os.path.dirname(os.path.abspath(__file__))
cache = json.load(open(sys.argv[1]))
conds = [(c.split(":")[0], float(c.split(":")[1])) for c in sys.argv[2].split(",")]
V = "-v" in sys.argv
O = {}
for l in open(HERE + "/logs/oracle3.tsv"):
    c = l.rstrip("\n").split("\t")
    O.setdefault((c[0], c[1]), {})[int(c[3])] = (list(map(int, c[4:9])), list(map(int, c[9:14])), c[14], c[15])
F = {}
for l in open(HERE + "/logs/feat3.tsv"):
    c = l.rstrip("\n").split("\t")
    if len(c) < 20: continue
    v = c[2:]
    F[(c[0], c[1])] = dict(laneL=int(v[1]), o64=list(map(int, v[5:21])))
def r23(o):
    per = 128 * 32; late = sum(o[9:16])
    return sum(o) * 10 >= 9 * 65536 or ((o[0] + o[1]) * 1000 >= 30 * per and o[8] * 1000 <= 30 * per and late * 10 >= 28 * per)
sets = {}
for ck, e in sorted(cache.items()):
    s, nm = ck.split("|", 1); k = (s, nm)
    if k not in O or k not in F: continue
    (sf, r5, rfd, r6d) = O[k][1]
    r = r5[0] / sf[0] - 1
    both = F[k]["laneL"] == 2
    tw, ta, tb = e["tc"]
    md = (tw[0], tw[1]) != (ta[0], ta[1]) or (tw[0], tw[1]) != (tb[0], tb[1])
    Fo, Of = e["g8"][0], e["g8"][1]
    e["f8"] = Fo / (Fo + Of) if Fo >= 256 else 0.0      # chained 8-gram scan at every 8th position
    if "g8s" in e:
        Fo, Of = e["g8s"]
        e["f8s"] = Fo / (Fo + Of) if Fo >= 64 else 0.0  # single-entry 8-gram table, every 32nd position
    for q in (5, 6, 7, 8):   # "hiest": est when the sharing is costlier than average (u <= q/10 est), else 0
        e["hiest%d" % q] = e["est"] if e["u"] * 10 <= e["est"] * q else 0.0
    hit = [v for v, t in conds if e[v] >= t]
    keep = both or r23(F[k]["o64"]) or md or bool(hit)
    split = both or not keep
    S = sets.setdefault(s, dict(n=0, sf=0, rf=0, r6=0, new=0, ns=0, miss=[], fk=[]))
    S["n"] += 1; S["sf"] += sf[0]
    S["rf"] += r5[0] if rfd != "keep" else sf[0]
    S["r6"] += r5[0] if r6d != "keep" else sf[0]
    S["new"] += r5[0] if split else sf[0]
    ins = [(O[k][t][1][1] / O[k][t][0][1] - 1, O[k][t][1][2] / O[k][t][0][2] - 1) for t in (1, 4)]
    badins = r > -0.02 and any(x > 0.05 for p in ins for x in p)
    if split and not both:
        S["ns"] += 1
        if (r > 0.03 or badins) and nm != "panel:webster": S["miss"].append("%s %+.2f%%%s" % (nm, 100 * r, " INS" if badins else ""))
    if not split and r < -0.005: S["fk"].append("%s %+.2f%%" % (nm, 100 * r))
    if V: print("%-5s %-36s r=%+7.2f%% %s %s" % (s, nm[:36], 100 * r, "SPLIT" if split else "keep ", ",".join(hit)))
for s, S in sorted(sets.items()):
    lim = min(S["rf"], S["r6"]) * 1.0005
    print("%-5s n=%3d splits=%3d new %+.3f%% (limit %+.3f%%) %s misses=%d FK=%d" % (s, S["n"], S["ns"], 100 * (S["new"] / S["sf"] - 1),
          100 * (lim / S["sf"] - 1), "OK" if S["new"] <= lim else "OVER", len(S["miss"]), len(S["fk"])))
    for m in S["miss"]: print("    MISS", m)
    if V:
        for m in S["fk"]: print("    FK", m)
