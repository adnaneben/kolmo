#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): writes bench/codecs.d/p4j-dw.json (lane D1's probes-d1/mkjson.py with DW's arms):
# p4j-dw-{runs,lite,mix,fast,strong,auto} (the final binary bench/bin/p4j-dw), the A/A arm p4j-dw-aa-{preset} (the
# same binary under a second name, bench/bin/p4j-dw-aa), and one arm set per step binary named on the command line.
# The base's arms are bench/codecs.d/p4j-r6fix.json's (p4j-r6fix-*, and its own A/A arm p4j-r6fix-aa-*).
#   python3 -I mkjson.py [STEP...]
import json, sys
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/"
POL = {"runs": 7, "lite": 8, "mix": 9, "fast": 10, "strong": 11, "auto": 12}
d = {}
def arms(name, binary):
    for p, k in POL.items():
        d["%s-%s" % (name, p)] = ["KW_POLICY=%d %sbin/%s c {i} {o}" % (k, B, binary), "%sbin/%s d {i} {o}" % (B, binary)]
arms("p4j-dw", "p4j-dw")
arms("p4j-dw-aa", "p4j-dw-aa")
for s in sys.argv[1:]:
    arms("p4j-dw-" + s, "p4j-dw-" + s)
open(B + "codecs.d/p4j-dw.json", "w").write(json.dumps(d, indent=2) + "\n")
print(" ".join(d))
