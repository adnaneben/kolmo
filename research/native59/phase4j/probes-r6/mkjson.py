#!/usr/bin/env python3
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. Writes bench/codecs.d/p4j-r6.json:
#   p4j-r6-{runs,lite,mix,fast,strong,auto}            the integrated build (bench/bin/p4j-r6), policies 7-12
#   p4j-r6-s1/-s2/-s4-{runs,...,auto}                   stage binaries: +M1, +M1+E1 (= +D2: same code), +D1
#   p4j-r6p0-{preset}-aa-r6                             A/A arm: bench/bin/p4j-r6p0 under a second name
# Stage +G2 is p4j-r6 itself. "base" is p4j-rf (codecs.d/p4j-rf.json), "P0" p4j-r6p0 (codecs.d/p4j-r6p0.json).
import json, sys
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
P = [("runs", 7), ("lite", 8), ("mix", 9), ("fast", 10), ("strong", 11), ("auto", 12)]
d = {}
def arm(name, binary, pol):
    d[name] = ["KW_POLICY=%d %s/bin/%s c {i} {o}" % (pol, B, binary), "%s/bin/%s d {i} {o}" % (B, binary)]
for p, k in P: arm("p4j-r6-%s" % p, "p4j-r6", k)
for s in ("s1", "s2", "s4"):
    for p, k in P: arm("p4j-r6-%s-%s" % (s, p), "p4j-r6-" + s, k)
for p, k in P: arm("p4j-r6p0-%s-aa-r6" % p, "p4j-r6p0", k)
json.dump(d, open(B + "/codecs.d/p4j-r6.json", "w"), indent=2)
print(len(d), "arms")
