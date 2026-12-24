#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only. Reads feat2's per-probe output for every tuning input and the
# oracle labels (oracle.py), and prints candidate estimates of the bytes the cut loses, sorted, with the labels.
#   python3 -I featana2.py ORACLE.tsv FEATDIR [MODE]
import sys, os, math
OR, FD = sys.argv[1], sys.argv[2]
MODE = sys.argv[3] if len(sys.argv) > 3 else "lit"
lab = {}
for l in open(OR).read().split("\n")[1:]:
    if not l.strip(): continue
    c = l.split("\t"); lab[c[0]] = (c[2], c[3], c[4], c[5], c[8])

def load(nm):
    f = os.path.join(FD, nm.replace(":", "_").replace("/", "_"))
    pr = []
    for l in open(f):
        if l.startswith("#"): continue
        v = list(map(int, l.split()))
        pr.append((v[0], v[1], v[2] / 100.0, v[3::2], v[4::2]))
    return pr

def f_of(l, a):
    return 1.0 if l < 12 else min(1.0, a / l)

def est(pr, M, weight, a=None):
    one = split = 0.0; bins_own = [0] * 16; bins_n = [0] * 16
    for side, b, h0, own, fst in pr:
        c = h0 if weight else 1.0
        for o, fs in zip(own, fst):
            bins_n[b] += 1; bins_own[b] += o >= 64
            if a is None:
                if side == 0: one += c * (o < M); split += c * (o < M)
                else:
                    one += c * (o < M and fs < M); split += c * (o < M)
            else:
                if side == 0: one += c * f_of(o, a); split += c * f_of(o, a)
                else: one += c * f_of(max(o, fs), a); split += c * f_of(o, a)
    return (split - one) / max(one, 1e-9), [bins_own[i] / max(1, bins_n[i]) for i in range(16)]

rows = []
for nm in lab:
    try: pr = load(nm)
    except FileNotFoundError: continue
    r = [nm, lab[nm][0], lab[nm][1], lab[nm][4]]
    for M in (16, 24, 32, 64):
        r.append(est(pr, M, True)[0])
    e, bo = est(pr, 0, True, 24.0)
    r.append(e)
    r.append(bo)
    rows.append(r)
k = int(os.environ.get("SORTCOL", "8"))
rows.sort(key=lambda r: r[k])
for r in rows:
    if r[1] == "both" and not os.environ.get("BOTH"): continue
    print("%-42s %-5s %8s  %s  | own64 b0 %.2f b1 %.2f b8 %.2f late %.2f all %.2f | %s" % (
        r[0][:42], r[1], r[2], " ".join("%6.2f%%" % (100 * v) for v in r[4:9]), r[9][0], r[9][1], r[9][8],
        sum(r[9][9:]) / 7, sum(r[9]) / 16, r[3][:40]))
