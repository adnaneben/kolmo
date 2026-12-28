#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, test only. One table of what keep (p4j-sf's frame) and split (p4j-r5's
# frame: lane T's two halves, the frame every later split also writes) cost on every input of the tuning sets, at 1 and
# 4 threads, from measurements other lanes made (no new encode):
#   tune, held: lane G2's g2diff rows (probes-g2/logs/g2diff-tune.tsv, -held.tsv; arms sf, r5, rf, g2 = p4j-r6's guard)
#   oos: the R6 frames verifier's oos-lite.tsv.metrics (claude/p4j-r6-verify-frames; arms sf, r5, rf, r6)
# Row: set name n T  sf: bytes enc dec encrss decrss  r5: (same)  rf_decision r6_decision
#   python3 -I oracle3.py > logs/oracle3.tsv
import os, sys, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); H = os.path.dirname(HERE)
WT = "/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_bd13c7e7-6f2-1"
out = []
for s, f in (("tune", H + "/probes-g2/logs/g2diff-tune.tsv"), ("held", H + "/probes-g2/logs/g2diff-held.tsv")):
    for l in open(f):
        c = l.rstrip("\n").split("\t")
        if len(c) < 30 or c[2] != "8": continue
        m = list(map(int, c[14:30]))
        nm = c[0][5:] if c[0].startswith("held:") else c[0]
        out.append([s, nm, c[1], c[3], c[7]] + [str(v) for v in m[0:4]] + [c[8]] + [str(v) for v in m[4:8]] + [c[5], c[4]])
met = subprocess.run(["git", "-C", WT, "show", "claude/p4j-r6-verify-frames:research/native59/phase4j/verify-r6f/logs/oos-lite.tsv.metrics"],
                     capture_output=True, text=True, check=True).stdout
def dec(a):
    return "keep" if a == "=sf" else ("split" if a == "=r5" else a)
for l in met.split("\n"):
    c = l.split("\t")
    if len(c) < 10 or not c[0].startswith("oos:"): continue
    arms = {}
    for i in range(3, len(c) - 9, 10):
        arms[(c[i], int(c[i + 1]))] = c[i + 2:i + 9]   # bytes enc encrss encfp dec decrss decfp
    for t in (1, 4):
        sf, r5, rf, r6 = (arms[(a, t)] for a in ("sf", "r5", "rf", "r6"))
        def d(x): return "keep" if x[0] == sf[0] and x[0] != r5[0] else ("split" if x[0] == r5[0] and x[0] != sf[0] else "both")
        row = [ "oos", c[0][4:], c[1], str(t)]
        for a in (sf, r5): row += [a[0], a[1], a[4], a[2], a[5]]
        row += [d(rf), d(r6)]
        out.append(row)
for r in out: print("\t".join(r))
