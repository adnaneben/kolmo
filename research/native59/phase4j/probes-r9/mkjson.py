#!/usr/bin/env python3
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code (probes-r8/mkjson.py for round 9). Writes bench/codecs.d/p4j-r9.json:
#   p4j-r9-{runs,lite,mix,fast,strong,auto}       the integrated build (bench/bin/p4j-r9 = claude/p4j-r8 + lane HW), policies 7-12
#   p4j-r9-aa-{preset}                             A/A arm: a byte copy of p4j-r9 (bench/bin/p4j-r9-aa)
#   p4j-r9-b0-{preset}                             the base claude/p4j-r8 8e55f739 rebuilt in this session (text identical
#                                                  to p4j-r8; control for image-page peaks)
# "base" is p4j-r8 (codecs.d/p4j-r8.json, with its A/A arm p4j-r8-aa-*); HW alone = p4j-hw-* (codecs.d/p4j-hw.json).
# BW, IK, IP and DQ changed no codec file, so +BW = +IK = +BW+IK = the base (p4j-bw has text identical to p4j-r8).
import json, os
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
P = [("runs", 7), ("lite", 8), ("mix", 9), ("fast", 10), ("strong", 11), ("auto", 12)]
d = {}
def arm(name, binary, pol):
    d[name] = ["KW_POLICY=%d %s/bin/%s c {i} {o}" % (pol, B, binary), "%s/bin/%s d {i} {o}" % (B, binary)]
for s in ("", "-aa", "-b0"):
    if not os.path.exists(B + "/bin/p4j-r9" + s): continue
    for p, k in P: arm("p4j-r9%s-%s" % (s, p), "p4j-r9" + s, k)
json.dump(d, open(B + "/codecs.d/p4j-r9.json", "w"), indent=2)
print(len(d), "arms")
