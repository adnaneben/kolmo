#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only. The candidate decision of the guard, version 2, on feat2's
# per-probe output, against the oracle labels: keep one block when
#   R1  the bytes-at-stake estimate (weight 2^(G*(H0-5)), match cost min(1, (A/len)^P)) is at least T;
#   R2  own repeats of at least 64 bytes cover at least C2 of all probe positions (the copy prefilter removes
#       nearly everything: the cut saves nothing);
#   R3  both of the first two sixteenths show own repeats (min >= R3A), the second half's first eighth almost none
#       (<= R3B: its prefix test would fail) and the rest of the second half many (>= R3C).
# Prints every error and the counts. Environment overrides the constants.
#   python3 -I decide2.py ORACLE.tsv FEATDIR
import sys, os
HERE = os.path.dirname(os.path.abspath(__file__))
exec(open(os.path.join(HERE, "featana2.py")).read().split("rows = []")[0])
E = lambda k, d: float(os.environ.get(k, d))
G, A, P, T = E("G", 1.0), E("A", 16), E("P", 2), E("T", 0.053)
C2, R3A, R3B, R3C = E("C2", 0.9), E("R3A", 0.015), E("R3B", 0.025), E("R3C", 0.4)

def feats(pr):
    one = split = 0.0; o64 = [0] * 16; cnt = [0] * 16
    for side, b, h0, own, fst in pr:
        c = 2 ** (G * (h0 - 5))
        for o, fs in zip(own, fst):
            cnt[b] += 1; o64[b] += o >= 64
            fo = 1.0 if o < 12 else min(1.0, (A / o) ** P)
            if side == 0: one += c * fo; split += c * fo
            else:
                m = max(o, fs); fm = 1.0 if m < 12 else min(1.0, (A / m) ** P)
                one += c * fm; split += c * fo
    cv = [o64[i] / cnt[i] for i in range(16)]
    return (split - one) / one, cv

def decide(e, cv):
    r = []
    if e >= T: r.append("1")
    if sum(cv) / 16 >= C2: r.append("2")
    if min(cv[0], cv[1]) >= R3A and cv[8] <= R3B and sum(cv[9:]) / 7 >= R3C: r.append("3")
    return r

if __name__ == "__main__":
    n = {"ok": 0, "FS": 0, "FK": 0, "both": 0}
    for nm in sorted(lab):
        L = lab[nm]
        e, cv = feats(load(nm))
        r = decide(e, cv)
        if L[0] == "both": n["both"] += 1; continue
        ok = (L[0] == "keep") == bool(r)
        tag = "ok" if ok else ("FS" if L[0] == "keep" else "FK")
        n[tag] += 1
        if not ok or os.environ.get("ALL"):
            print("%-3s %-40s %-5s %8s est %6.2f%% rules=%-3s own64 all %.2f b0 %.2f b1 %.2f b8 %.2f late %.2f | %s" % (
                tag, nm[:40], L[0], L[1], 100 * e, "".join(r), sum(cv) / 16, cv[0], cv[1], cv[8], sum(cv[9:]) / 7, L[4][:40]))
    print(n)
