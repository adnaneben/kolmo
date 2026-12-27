#!/usr/bin/env python3
# CLAUDE 2026-12-27 (lane LC): new file, not Codex code (probes-r9/mkjson.py for lane LC). Writes bench/codecs.d/p4j-lc.json:
#   p4j-lc-{runs,lite,mix,fast,strong,auto}   bench/bin/p4j-lc, policies 7-12. Lane LC stopped at its step-0 gate, so
#                                             p4j-lc is claude/p4j-lc's tip, whose text is identical to p4j-r9's
#                                             (probes-lc/logs/textcmp-p4j-lc.log); its A/A arm against p4j-r9 is p4j-r9-aa.
import json
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
P = [("runs", 7), ("lite", 8), ("mix", 9), ("fast", 10), ("strong", 11), ("auto", 12)]
d = {}
for p, k in P:
    d["p4j-lc-" + p] = ["KW_POLICY=%d %s/bin/p4j-lc c {i} {o}" % (k, B), "%s/bin/p4j-lc d {i} {o}" % B]
json.dump(d, open(B + "/codecs.d/p4j-lc.json", "w"), indent=2)
print(len(d), "arms")
