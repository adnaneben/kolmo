#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file, not Codex code (probes-r9/mkjson.py for lane SC). Writes bench/codecs.d/p4j-sc.json:
#   p4j-sc-{runs,lite,mix,fast,strong,auto}      lane SC's build (bench/bin/p4j-sc), policies 7-12
#   p4j-sc-aa-{preset}                           A/A arm: a byte copy of p4j-sc (bench/bin/p4j-sc-aa)
#   p4j-sc-b0-{preset}                           the base claude/p4j-r9 895f715b rebuilt in this lane's session (control
#                                                for freshly linked image pages)
# The base p4j-r9-* and its A/A arm p4j-r9-aa-* are in codecs.d/p4j-r9.json.
import json, os
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
P = [("runs", 7), ("lite", 8), ("mix", 9), ("fast", 10), ("strong", 11), ("auto", 12)]
d = {}
def arm(name, binary, pol):
    d[name] = ["KW_POLICY=%d %s/bin/%s c {i} {o}" % (pol, B, binary), "%s/bin/%s d {i} {o}" % (B, binary)]
for s in ("", "-aa", "-b0"):
    if not os.path.exists(B + "/bin/p4j-sc" + s): continue
    for p, k in P: arm("p4j-sc%s-%s" % (s, p), "p4j-sc" + s, k)
json.dump(d, open(B + "/codecs.d/p4j-sc.json", "w"), indent=2)
print(len(d), "arms")
