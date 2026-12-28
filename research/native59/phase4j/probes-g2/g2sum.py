#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only. Summary of g2diff.py rows (lite, 32-64 MiB), per set:
#   totals of bytes, encode and decode instructions, and the largest encoder and decoder peaks for p4j-sf, p4j-r5, p4j-rf
#   and p4j-g2, at each thread count; the guards' decisions; the bar per input.
# The bar (ROUND6.md section 8), per input and thread count, for an encoder X against p4j-sf: bytes <= 1.04x, encode
# and decode instructions <= 1.10x, encoder and decoder max RSS <= p4j-sf's + TOL (1 MiB of measurement noise). The
# split (p4j-r5's frame) "meets the bar" when it does so at every thread count. Then for a guard:
#   right  = keeps where the split misses the bar, splits where it meets it (or all frames equal: lane L cuts);
#   FS     = splits where the split misses the bar (the bar is missed);
#   FK     = keeps where the split meets it (p4j-sf's frame where p4j-r5's is as good: the exception of the brief).
#   python3 -I g2sum.py G2DIFF.tsv [SETNAME]     prints the summary; with -v every input's line
import sys
rows = {}
for l in open(sys.argv[1]):
    f = l.rstrip("\n").split("\t")
    if len(f) < 30 or f[2] != "8": continue
    m = list(map(int, f[14:30]))
    rows.setdefault(f[0], {})[int(f[3])] = dict(n=int(f[1]), g2=f[4], rf=f[5], z=dict(sf=int(f[7]), r5=int(f[8]), rf=int(f[9]), g2=int(f[10])),
        ok=f[11] == "ok" and f[12] == "ok" and "FAIL" not in f[13],
        e={a: m[4 * i:4 * i + 4] for i, a in enumerate(("sf", "r5", "rf", "g2"))})
TOL = 1 << 20
V = "-v" in sys.argv
def meets(r, arm):
    s, x = r["e"]["sf"], r["e"][arm]
    why = []
    if r["z"][arm] > 1.04 * r["z"]["sf"]: why.append("bytes")
    if x[0] > 1.10 * s[0]: why.append("enc")
    if x[1] > 1.10 * s[1]: why.append("dec")
    if x[2] > s[2] + TOL: why.append("encpk")
    if x[3] > s[3] + TOL: why.append("decpk")
    return why
cnt = {"g2": {"right": 0, "FS": 0, "FK": 0}, "rf": {"right": 0, "FS": 0, "FK": 0}}
bad = []
thr = sorted({t for r in rows.values() for t in r})
tot = {t: {a: [0, 0, 0, 0, 0] for a in ("sf", "r5", "rf", "g2")} for t in thr}
lines = []
for nm in sorted(rows):
    R = rows[nm]
    if not all(R[t]["ok"] for t in R): bad.append(nm)
    miss = {t: meets(R[t], "r5") for t in R}
    split_ok = all(not miss[t] for t in R)
    for t in R:
        for a in ("sf", "r5", "rf", "g2"):
            e = R[t]["e"][a]; T = tot[t][a]
            T[0] += R[t]["z"][a]; T[1] += e[0]; T[2] += e[1]; T[3] = max(T[3], e[2]); T[4] = max(T[4], e[3])
    tags = {}
    for g in ("g2", "rf"):
        d = R[thr[0]][g]
        if any(R[t][g] != d for t in R): d = "THREAD-DEPENDENT"
        if d == "both": tag = "right"
        elif d == "keep": tag = "FK" if split_ok else "right"
        elif d == "split": tag = "right" if split_ok else "FS"
        else: tag = "FS"; bad.append(nm)
        cnt[g][tag] += 1; tags[g] = (d, tag)
    t0 = thr[0]
    lines.append("%-44s %9d g2 %-5s %-5s rf %-5s %-5s r5/sf %+6.2f%% g2/sf %+6.2f%% split-misses %s" % (
        nm[:44], R[t0]["n"], tags["g2"][0], tags["g2"][1], tags["rf"][0], tags["rf"][1],
        100 * (R[t0]["z"]["r5"] / R[t0]["z"]["sf"] - 1), 100 * (R[t0]["z"]["g2"] / R[t0]["z"]["sf"] - 1),
        ",".join("%s@%dT" % (w, t) for t in sorted(miss) for w in miss[t]) or "-"))
name = sys.argv[2] if len(sys.argv) > 2 and sys.argv[2] != "-v" else sys.argv[1]
print("set %s: %d inputs (lite, 32-64 MiB); failing rows (decode, thread, old decoders, OTHER): %d %s" % (
    name, len(rows), len(bad), " ".join(bad)))
for g in ("g2", "rf"):
    c = cnt[g]; print("  guard %s: right %d, false splits %d, false keeps %d" % (g, c["right"], c["FS"], c["FK"]))
for t in thr:
    print("  %dT totals: %s" % (t, "  ".join("%s %d B, enc %.3f G, dec %.3f G, peaks %.1f/%.1f MiB" % (
        a, T[0], T[1] / 1e9, T[2] / 1e9, T[3] / 2**20, T[4] / 2**20) for a, T in tot[t].items())))
    s = tot[t]["sf"]
    print("  %dT vs p4j-sf: %s" % (t, "  ".join("%s bytes %+.2f%% enc %+.2f%% dec %+.2f%%" % (
        a, 100 * (T[0] / s[0] - 1), 100 * (T[1] / s[1] - 1), 100 * (T[2] / s[2] - 1)) for a, T in tot[t].items() if a != "sf")))
if V:
    for l in lines: print(l)
else:
    for l in lines:
        if " FS " in l or " FK " in l: print(l)
