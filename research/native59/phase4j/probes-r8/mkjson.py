#!/usr/bin/env python3
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code (probes-r7/mkjson.py for round 8). Writes bench/codecs.d/p4j-r8.json:
#   p4j-r8-{runs,lite,mix,fast,strong,auto}              the integrated build (bench/bin/p4j-r8, commit a94e7a65 = L2), policies 7-12
#   p4j-r8-aa-{preset}                                    A/A arm: a byte copy of p4j-r8 (bench/bin/p4j-r8-aa), if present
#   p4j-r8-s1/-s2/-s3/-s4-{preset}                        stage binaries: +IL, +IL+BF, +IL+BF+EL, +DC (merge 2a4dd824; it was
#                                                         bench/bin/p4j-r8 during the stacking sessions)
#   p4j-r8-b0-{preset}                                    the base ef762266 rebuilt in this session (same text as p4j-r7c)
#   p4j-r8-L2-{preset}                                    layout candidate: the merged tree with bf_emit_counted() noinline
#                                                         (same text as the final p4j-r8)
# "base" is p4j-r7c (codecs.d/p4j-r7c.json, with its own A/A arm p4j-r7c-aa-*); +RX = base and +TF = +EL (no codec
# change); IL alone = p4j-il-*, BF alone = p4j-bf-*, EL alone = p4j-el-*, DC alone = p4j-dc-* (the lanes' definitions).
import json, os
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
P = [("runs", 7), ("lite", 8), ("mix", 9), ("fast", 10), ("strong", 11), ("auto", 12)]
d = {}
def arm(name, binary, pol):
    d[name] = ["KW_POLICY=%d %s/bin/%s c {i} {o}" % (pol, B, binary), "%s/bin/%s d {i} {o}" % (B, binary)]
for s in ("", "-aa", "-s1", "-s2", "-s3", "-s4", "-b0", "-L2"):
    if not os.path.exists(B + "/bin/p4j-r8" + s): continue
    for p, k in P: arm("p4j-r8%s-%s" % (s, p), "p4j-r8" + s, k)
json.dump(d, open(B + "/codecs.d/p4j-r8.json", "w"), indent=2)
print(len(d), "arms")
