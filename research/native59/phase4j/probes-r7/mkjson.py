#!/usr/bin/env python3
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code (probes-r6/mkjson.py for round 7). Writes bench/codecs.d/p4j-r7.json:
#   p4j-r7-{runs,lite,mix,fast,strong,auto}              the integrated build (bench/bin/p4j-r7), policies 7-12
#   p4j-r7-aa-{preset}                                    A/A arm: a byte copy of p4j-r7 (bench/bin/p4j-r7-aa)
#   p4j-r7-s1/-s2/-s3-{preset}                            stage binaries: +GT, +GT+DW, +GT+DW+DR (+EN = p4j-r7)
#   p4j-r7-dwdr-{preset}                                  decoder stack DW + DR on p4j-r6fix (DA changed no code)
# "base" is p4j-r6fix (codecs.d/p4j-r6fix.json, with its own A/A arm p4j-r6fix-aa-*); +EP = base (EP changed no
# code); DW alone = p4j-dw-*, DR alone = p4j-dr-* (the lanes' own definitions); DA alone = base (same machine code).
import json
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
P = [("runs", 7), ("lite", 8), ("mix", 9), ("fast", 10), ("strong", 11), ("auto", 12)]
d = {}
def arm(name, binary, pol):
    d[name] = ["KW_POLICY=%d %s/bin/%s c {i} {o}" % (pol, B, binary), "%s/bin/%s d {i} {o}" % (B, binary)]
for p, k in P: arm("p4j-r7-%s" % p, "p4j-r7", k)
for p, k in P: arm("p4j-r7-aa-%s" % p, "p4j-r7-aa", k)
for s in ("s1", "s2", "s3", "dwdr"):
    for p, k in P: arm("p4j-r7-%s-%s" % (s, p), "p4j-r7-" + s, k)
json.dump(d, open(B + "/codecs.d/p4j-r7.json", "w"), indent=2)
print(len(d), "arms")
