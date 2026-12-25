#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): summary of ab.sh logs: per file and binary the median instructions and cycles over the
# reps, the change NEW vs OLD per file, and the totals. ab_sum.py LOG OLDNAME NEWNAME
import sys, collections, statistics
log, old, new = sys.argv[1], sys.argv[2], sys.argv[3]
d = collections.defaultdict(lambda: collections.defaultdict(list))
order = []
bad = 0
for line in open(log):
    w = line.split()
    if len(w) != 7: continue
    f, pol, b, ins, cyc, mem, ok = w
    if ok != "ok": bad += 1
    if (f, pol) not in order: order.append((f, pol))
    d[(f, pol)][b].append((int(ins), int(cyc), int(mem)))
tot = collections.defaultdict(float)
print(f"{'file':34} pol  instr {old}->{new}         cycles (median)                   peak MiB")
for k in order:
    o, n = d[k][old], d[k][new]
    if not o or not n: continue
    oi, ni = statistics.median(x[0] for x in o), statistics.median(x[0] for x in n)
    oc, nc = statistics.median(x[1] for x in o), statistics.median(x[1] for x in n)
    om, nm = max(x[2] for x in o) / 2**20, max(x[2] for x in n) / 2**20
    tot["oi"] += oi; tot["ni"] += ni; tot["oc"] += oc; tot["nc"] += nc
    print(f"{k[0][:34]:34} {k[1]:3} {oi/1e6:9.0f} {ni/1e6:9.0f} {100*(ni/oi-1):+6.2f}%  {oc/1e6:9.0f} {nc/1e6:9.0f} {100*(nc/oc-1):+6.2f}%  {om:7.1f} {nm:7.1f}")
print(f"TOTAL instr {tot['oi']/1e6:.0f} -> {tot['ni']/1e6:.0f} ({100*(tot['ni']/tot['oi']-1):+.2f}%, {(tot['ni']-tot['oi'])/1e6:+.0f} M); "
      f"cycles {tot['oc']/1e6:.0f} -> {tot['nc']/1e6:.0f} ({100*(tot['nc']/tot['oc']-1):+.2f}%, {(tot['nc']-tot['oc'])/1e6:+.0f} M); bad {bad}")
