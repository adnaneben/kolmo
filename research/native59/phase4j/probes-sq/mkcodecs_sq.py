#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file (after claude/p4j-dq's probes-dq/mkcodecs.py). Writes bench/codecs.d/p4j-sq.json:
# p4j-sq (895f715b rebuilt by mksq.sh plain: __text identical to p4j-r9) at policies 7-12 (runs, lite, mix, fast,
# strong, auto), its A/A copy p4j-sq-aa (same six), and the oracle / probe arms: p4j-sq-o1m (PJM_SEG_BYTES = 1 MiB,
# six policies), p4j-sq-o1mK4 (1 MiB with K in {1,2,3,4,8}), p4j-sq-o2m (2 MiB) and p4j-sq-ht (lane DQ's DQ_HT probe:
# optimal alphabetic head tree, floor 12) at lite, mix, fast, strong. Each arm decodes with its own build.
#   python3 mkcodecs_sq.py OUT.json
import json, sys
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/"
P = {"runs": 7, "lite": 8, "mix": 9, "fast": 10, "strong": 11, "auto": 12}
d = {}
def arm(b, k): d["%s-%s" % (b, k)] = ["KW_POLICY=%d %s%s c {i} {o}" % (P[k], B, b), "%s%s d {i} {o}" % (B, b)]
for b in ("p4j-sq", "p4j-sq-aa", "p4j-sq-o1m"):
    for k in P: arm(b, k)
for b in ("p4j-sq-o1mK4", "p4j-sq-o2m", "p4j-sq-ht"):
    for k in ("lite", "mix", "fast", "strong"): arm(b, k)
json.dump(d, open(sys.argv[1], "w"), indent=2)
print(len(d), "arms")
