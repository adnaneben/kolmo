#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): writes bench/codecs.d/p4j-d1.json: p4j-d1-{runs,lite,mix,fast,strong,auto} (the final
# binary bench/bin/p4j-d1), the A/A arm p4j-r6p0-{preset}-aa-d1 (the base under a second name), and one arm set per
# step binary named on the command line (p4j-d1-s1 ...).
#   python3 -I mkjson.py [STEP...]
import json, sys
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/"
POL = {"runs": 7, "lite": 8, "mix": 9, "fast": 10, "strong": 11, "auto": 12}
d = {}
def arms(name, binary):
    for p, k in POL.items():
        d["%s-%s" % (name, p)] = ["KW_POLICY=%d %sbin/%s c {i} {o}" % (k, B, binary), "%sbin/%s d {i} {o}" % (B, binary)]
arms("p4j-d1", "p4j-d1")
for p, k in POL.items():
    d["p4j-r6p0-%s-aa-d1" % p] = ["KW_POLICY=%d %sbin/p4j-r6p0 c {i} {o}" % (k, B), "%sbin/p4j-r6p0 d {i} {o}" % B]
for s in sys.argv[1:]:
    arms("p4j-d1-" + s, "p4j-d1-" + s)
open(B + "codecs.d/p4j-d1.json", "w").write(json.dumps(d, indent=2) + "\n")
print(" ".join(d))
