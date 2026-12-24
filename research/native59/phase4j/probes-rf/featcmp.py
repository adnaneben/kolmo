#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, a probe, not codec code. One line per input: the oracle (lane T's split
# against p4j-sf: bytes, encode/decode instructions, peaks; "ok" when within +1% / +5% / +5% / no higher) and, per
# probe configuration, o1 (mean over the second half's 8 bins), o1x (bins 9-15), cov (mean of `any`, all bins),
# cov0 (first eighth, bins 0-1). Usage: featcmp.py ORACLE.tsv [FEATS.tsv]   (FEATS: name<TAB>feat line; default the
# feature column of ORACLE.tsv)
import sys
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1]) if l.strip()]
F = {}
if len(sys.argv) > 2:
    for l in open(sys.argv[2]):
        if l.strip(): a, b = l.rstrip("\n").split("\t", 1); F[a] = b
def feats(s):
    out = {}
    for tok in s.split(" "):
        if tok.startswith("c") and "=" in tok:
            name, rest = tok.split("=", 1); parts = rest.split(";")
            d = {}
            for p in parts[1:]:
                k, v = p.split("="); d[k] = [float(x) for x in v.split(",")]
            out[name] = d
        elif tok.startswith("PF") and "=" in tok:
            k, v = tok.split("="); out[k] = v
    return out
pct = lambda a, b: 100.0 * (a - b) / b if b > 0 else 0
cfgs = None
for r in rows:
    name = r[0]
    sb, se, sd, sre, srd = (int(x) for x in r[2:7]); rb, re_, rd, rre, rrd = (int(x) for x in r[9:14])
    f = feats(F.get(name, r[16]))
    if cfgs is None:
        cfgs = sorted(k for k in f if k.startswith("c"))
        print("%-34s %7s %6s %6s %4s %4s  " % ("input", "bytes%", "enc%", "dec%", "pkE", "pkD") +
              "  ".join("%-27s" % c for c in cfgs) + "  PF z")
    ok = rb <= sb * 1.01 and re_ <= se * 1.05 and rd <= sd * 1.05 and rre <= sre and rrd <= srd
    same = rb == sb and r[8] == r[15]
    cells = []
    for c in cfgs:
        d = f[c]
        o1 = sum(d["o1"]) / 8; o1x = sum(d["o1"][1:]) / 7
        cov = sum(d["any"]) / 16; cov0 = (d["any"][0] + d["any"][1]) / 2
        cells.append("%.3f %.3f %.3f %.3f" % (o1, o1x, cov, cov0))
    print("%-34s %+7.2f %+6.1f %+6.1f %+4.0f %+4.0f %s " % (name[:34], pct(rb, sb), pct(re_, se), pct(rd, sd), pct(rre, sre),
          pct(rrd, srd), "ok  " if ok else ("same" if same else "BAD ")) + "  ".join("%-27s" % x for x in cells) +
          "  " + f.get("PF", "?"))
