#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, a probe, not codec code. Reads featrun.py's TSV and prints, per input, the
# oracle (does lane T's split meet the lane-RF targets against p4j-sf: bytes <= +1%, encode and decode instructions
# <= +5%, peaks <= p4j-sf's) beside the candidate signals, so that a rule can be chosen by hand.
#   python3 -I featana.py feat.tsv [CONFIG]      CONFIG e.g. c64_128_4096 (default)
import sys
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1]) if l.strip()]
CFG = sys.argv[2] if len(sys.argv) > 2 else "c64_128_4096"
def feats(s):
    out = {}
    for tok in s.split(" "):
        if tok.startswith("c") and "=" in tok:
            name, rest = tok.split("=", 1)
            parts = rest.split(";")
            d = {"ms": float(parts[0][:-2])}
            for p in parts[1:]:
                k, v = p.split("="); d[k] = [float(x) for x in v.split(",")]
            out[name] = d
        elif tok.startswith("PF"):
            k, v = tok.split("="); out[k] = v
    return out
print("%-38s %6s %8s %7s %7s %6s %6s | %5s %5s %5s %5s %5s | %s" % ("input", "MiB", "bytes%", "enc%", "dec%", "pkE%", "pkD%",
      "o1", "o1max", "own2", "any1", "own1h", "sf / r5 modes, PF"))
for r in rows:
    name, n = r[0], int(r[1])
    sb, se, sd, sre, srd = (int(x) for x in r[2:7]); smod = r[8]
    rb, re_, rd, rre, rrd = (int(x) for x in r[9:14]); rmod = r[15]
    f = feats(r[16])
    c = f[CFG]
    o1 = sum(c["o1"]) / 8; o1m = max(c["o1"])
    own2 = sum(c["own"][8:]) / 8; any1 = sum(c["any"]) / 16; own1h = sum(c["own"][:2]) / 2
    pct = lambda a, b: 100.0 * (a - b) / b if b > 0 else 0
    ok = rb <= sb * 1.01 and re_ <= se * 1.05 and rd <= sd * 1.05 and rre <= sre and rrd <= srd
    tag = "SPLIT-OK" if ok else ("same" if rb == sb and smod == rmod else "bad")
    def short(m):
        return m.replace("COPIED_COLUMN", "CC").replace("COLUMN", "C").replace("DIFFERENCE", "D").replace("/c1", "")
    print("%-38s %6.1f %+8.2f %+7.1f %+7.1f %+6.0f %+6.0f | %5.3f %5.3f %5.3f %5.3f %5.3f | %-8s %s || %s %s %s %s" % (
        name[:38], n / 2**20, pct(rb, sb), pct(re_, se), pct(rd, sd), pct(rre, sre), pct(rrd, srd), o1, o1m, own2, any1,
        own1h, tag, short(smod)[:40], short(rmod)[:60], f.get("PF"), f.get("PF1"), f.get("PF2")))
