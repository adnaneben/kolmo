# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code; an integration helper kept as a record (scratch paths as used).
import json
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/"
pol = {"runs": 7, "lite": 8, "mix": 9, "fast": 10, "strong": 11, "auto": 12}
d = {}
for name, p in pol.items():
    d["p4j-r5-" + name] = ["KW_POLICY=%d %sp4j-r5 c {i} {o}" % (p, B), "%sp4j-r5 d {i} {o}" % B]
# stacking arms: s1 = p4j-sf + V, s2 = + W, s3 = + U (p4j-r5 = + T)
for s in ("s1", "s2", "s3"):
    for name in ("lite", "mix", "fast"):
        d["p4j-r5-%s-%s" % (s, name)] = ["KW_POLICY=%d %sp4j-r5-%s c {i} {o}" % (pol[name], B, s), "%sp4j-r5-%s d {i} {o}" % (B, s)]
# A/A arms (p4j-sf again)
for name in ("lite", "fast"):
    d["p4j-sf-%s-aa-r5" % name] = ["KW_POLICY=%d %sp4j-sf c {i} {o}" % (pol[name], B), "%sp4j-sf d {i} {o}" % B]
json.dump(d, open(B[:-4] + "codecs.d/p4j-r5.json", "w"), indent=2)
print(len(d), "codecs:", " ".join(d))
