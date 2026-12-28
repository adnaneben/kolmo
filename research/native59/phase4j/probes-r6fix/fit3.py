#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, analysis only. Joins logs/feat3.tsv (feat3 probe) with logs/oracle3.tsv
# (what keep and split cost) and evaluates a candidate rule of lite's split guard, version 3, on the tuning sets.
#   python3 -I fit3.py [-v] [RULE]     RULE: a name in RULES below (default "v3")
# Per input: r = split bytes / keep bytes - 1 (1T; the frames do not depend on the thread count); the instruction
# ratios split/keep at 1T and 4T (encode, decode). A decision costs:
#   keep:  0 bytes (p4j-sf's frame); split: r.
# Targets (brief): per set, total bytes <= min(rf's, r6's total) + 0.05%; per input, split only where r <= +3%
# (webster's +3.5% excepted by the brief); where the split is not smaller by more than 2%, its instructions within
# +5% of keep's.
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
V = "-v" in sys.argv
args = [a for a in sys.argv[1:] if a != "-v"]
RULE = args[0] if args else "v3"
O = {}
for l in open(HERE + "/logs/oracle3.tsv"):
    c = l.rstrip("\n").split("\t")
    k = (c[0], c[1]); t = int(c[3])
    sf = list(map(int, c[4:9])); r5 = list(map(int, c[9:14]))
    O.setdefault(k, {"n": int(c[2]), "T": {}, "rf": c[14], "r6": c[15]})["T"][t] = (sf, r5)
FT = {}
for l in open(HERE + "/logs/feat3.tsv"):
    c = l.rstrip("\n").split("\t")
    if len(c) < 10: continue
    s, nm = c[0], c[1]
    v = c[2:]
    f = dict(n=int(v[0]), laneL=int(v[1]), g2keep=int(v[2]), one=int(v[3]), two=int(v[4]),
             o64=list(map(int, v[5:21])))
    w = list(map(int, v[21:27])); f.update(wm=w[0], wl=w[1], am=w[2], al=w[3], bm=w[4], bl=w[5])
    x = v[27:]
    f.update(nf64=int(x[0]), nf32=int(x[1]), nfany=int(x[2]), nown=int(x[3]), no64h1=int(x[4]), uone=int(x[5]),
             utwo=int(x[6]), ms=float(x[7]))
    f["est"] = f["two"] / f["one"] - 1; f["uest"] = f["utwo"] / f["uone"] - 1
    FT[(s, nm)] = f

def g2(f):
    o = f["o64"]; per = 128 * 32; allp = sum(o); late = sum(o[9:16])
    return f["two"] * 1000 >= f["one"] * 1056 or allp * 10 >= 9 * 65536 or \
        ((o[0] + o[1]) * 1000 >= 30 * per and o[8] * 1000 <= 30 * per and late * 10 >= 28 * per)

def modes_differ(f):
    return (f["wm"], f["wl"]) != (f["am"], f["al"]) or (f["wm"], f["wl"]) != (f["bm"], f["bl"])

RULES = {
    "g2": lambda f: g2(f),
    "keepall": lambda f: True,
}
def v3(f, P=None):
    P = P or {}
    if g2(f): return True
    if modes_differ(f): return True
    return False
RULES["v3"] = v3

def evaluate(rule, verbose=False):
    sets = {}
    for k, o in sorted(O.items()):
        s, nm = k
        if k not in FT: continue
        f = FT[k]
        sf1, r51 = o["T"][1]
        both = f["laneL"] == 2
        keep = True if both else rule(f)
        r = r51[0] / sf1[0] - 1
        e = sets.setdefault(s, dict(n=0, sf=0, r5=0, rf=0, r6=0, new=0, FS=[], FK=[], miss=[], split=0))
        e["n"] += 1
        def z(dec): return r51[0] if (dec == "split" or (dec == "both" and both)) else sf1[0]
        e["sf"] += sf1[0]; e["r5"] += r51[0]
        e["rf"] += sf1[0] if o["rf"] == "keep" else r51[0]
        e["r6"] += sf1[0] if o["r6"] == "keep" else r51[0]
        if both: e["new"] += r51[0]; continue
        e["new"] += sf1[0] if keep else r51[0]
        ins = []
        for t in (1, 4):
            a, b = o["T"][t]
            ins.append((b[1] / a[1] - 1, b[2] / a[2] - 1))
        bad_ins = r > -0.02 and any(x > 0.05 for p in ins for x in p)
        oksplit = r <= 0.03 and not bad_ins
        if not keep:
            e["split"] += 1
            if not oksplit and nm != "panel:webster": e["miss"].append((nm, r, ins))
        else:
            if r < -0.005: e["FK"].append((nm, r))
        if verbose:
            print("%-5s %-34s %s r=%+7.2f%% est=%.4f uest=%.4f modes=%d/%d %d/%d %d/%d nf64=%d nf32=%d nfany=%d nown=%d %s" % (
                s, nm[:34], "keep " if keep else "SPLIT", 100 * r, f["est"], f["uest"], f["wm"], f["wl"], f["am"], f["al"],
                f["bm"], f["bl"], f["nf64"], f["nf32"], f["nfany"], f["nown"],
                "MISS" if (not keep and not oksplit) else ""))
    for s, e in sets.items():
        lim = min(e["rf"], e["r6"]) * 1.0005
        print("%-5s n=%3d split=%3d new %+.3f%% vs sf | rf %+.3f%% r6 %+.3f%% | %s | misses %d FK(<-0.5%%) %d" % (
            s, e["n"], e["split"], 100 * (e["new"] / e["sf"] - 1), 100 * (e["rf"] / e["sf"] - 1), 100 * (e["r6"] / e["sf"] - 1),
            "TOTAL OK" if e["new"] <= lim else "TOTAL OVER", len(e["miss"]), len(e["FK"])))
        for m in e["miss"]: print("   MISS %s r=%+.2f%% ins=%s" % (m[0], 100 * m[1], ["%+.1f/%+.1f" % (100 * a, 100 * b) for a, b in m[2]]))
    return sets

if __name__ == "__main__":
    evaluate(RULES[RULE], V)
