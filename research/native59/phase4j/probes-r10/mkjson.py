#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): new file, not Codex code (probes-sc/mkjson.py for the round-10 integration). Writes bench/codecs.d/p4j-r10.json:
#   p4j-r10-{runs,lite,mix,fast,strong,auto}      the integrated build (bench/bin/p4j-r10), policies 7-12
#   p4j-r10-aa-{preset}                           A/A arm: a byte copy of p4j-r10 (bench/bin/p4j-r10-aa)
#   p4j-r10-b0-{preset}                           the base claude/p4j-r9 895f715b rebuilt in R10's session (control
#                                                for freshly linked image pages)
# The base p4j-r9-* and its A/A arm p4j-r9-aa-* are in codecs.d/p4j-r9.json.
import json, os
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
P = [("runs", 7), ("lite", 8), ("mix", 9), ("fast", 10), ("strong", 11), ("auto", 12)]
d = {}
def arm(name, binary, pol):
    d[name] = ["KW_POLICY=%d %s/bin/%s c {i} {o}" % (pol, B, binary), "%s/bin/%s d {i} {o}" % (B, binary)]
for s in ("", "-aa", "-b0"):
    if not os.path.exists(B + "/bin/p4j-r10" + s): continue
    for p, k in P: arm("p4j-r10%s-%s" % (s, p), "p4j-r10" + s, k)
json.dump(d, open(B + "/codecs.d/p4j-r10.json", "w"), indent=2)
print(len(d), "arms")
