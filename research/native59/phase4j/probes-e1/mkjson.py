#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Writes bench/codecs.d/p4j-e1.json: lane E1's binary at every
# preset (runs, lite, mix, fast, strong, auto) and an A/A arm of the base (p4j-r6p0 under the names *-aa-e1).
import json
O = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217"
B = O + "/bench/bin/"
pol = {"runs": 7, "lite": 8, "mix": 9, "fast": 10, "strong": 11, "auto": 12}
d = {}
for p, k in pol.items():
    d["p4j-e1-" + p] = ["KW_POLICY=%d %sp4j-e1 c {i} {o}" % (k, B), "%sp4j-e1 d {i} {o}" % B]
for p, k in pol.items():
    d["p4j-r6p0-%s-aa-e1" % p] = ["KW_POLICY=%d %sp4j-r6p0 c {i} {o}" % (k, B), "%sp4j-r6p0 d {i} {o}" % B]
with open(O + "/bench/codecs.d/p4j-e1.json", "w") as f:
    json.dump(d, f, indent=2)
print("wrote", len(d), "arms")
