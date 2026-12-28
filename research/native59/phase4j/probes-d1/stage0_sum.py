#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): step-0 table from stage0.sh's log: per file and policy, the median over the decodes of
# each stage (ns), the inverse calls (column length, mode), and totals in Mcycles at GHZ.
#   stage0_sum.py LOG [GHZ]
import sys, collections, statistics
log = sys.argv[1]; ghz = float(sys.argv[2]) if len(sys.argv) > 2 else 4.36
st = collections.defaultdict(lambda: collections.defaultdict(list))   # (f,pol) -> stage -> [ns per rep]
inv = collections.defaultdict(list)                                    # (f,pol,rep) -> [(n, mode)]
modes = {}
order = []
for line in open(log):
    w = line.split()
    if len(w) < 4 or w[3] not in ("D1", "D1INV", "D1MODE", "D1PJM"): continue
    f, pol, rep = w[0], w[1], w[2]
    if (f, pol) not in order: order.append((f, pol))
    if w[3] == "D1": st[(f, pol)][w[4]].append(int(w[5]))
    elif w[3] == "D1MODE": inv[(f, pol, rep)].append((int(w[5]), int(w[7])))
stages = ["model", "hist", "prefix", "links", "walkrun", "rank", "save", "place", "chains", "inverse"]
tot = collections.defaultdict(lambda: collections.defaultdict(float))
print("file\tpol\tcolumns(n:mode)\t" + "\t".join(stages) + "\tbuild\tcopies  (ms, median of reps)")
for f, pol in order:
    d = st[(f, pol)]
    med = {s: statistics.median(d[s]) if d[s] else 0 for s in stages}
    build = med["hist"] + med["prefix"] + med["links"]
    cols = " ".join(f"{n}:{m}" for n, m in inv[(f, pol, "1")])
    print(f"{f[:34]}\t{pol}\t{cols}\t" + "\t".join(f"{med[s]/1e6:.2f}" for s in stages) +
          f"\t{build/1e6:.2f}\t{(med['save']+med['place'])/1e6:.2f}")
    for s in stages: tot[pol][s] += med[s]
    tot[pol]["build"] += build
    tot[pol]["copies"] += med["save"] + med["place"]
print()
for pol in sorted(tot):
    t = tot[pol]
    print(f"policy {pol} totals Mcycles at {ghz} GHz: " +
          ", ".join(f"{s} {t[s]*ghz/1e6:.0f}" for s in stages + ["build", "copies"]))
