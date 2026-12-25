#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Panel totals of bench.py rows (30 files): per preset and
# binary, encode and decode cycles summed over the files, the change against BASE (p4j-r7c unless given), and the A/A
# arm p4j-r7c-aa against p4j-r7c. Also checks that every arm wrote the same output size as p4j-r7 per file and preset.
#   benchsum.py ROWS.tsv [BASE]
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])][1:]
base = sys.argv[2] if len(sys.argv) > 2 else "p4j-r7c"
P = ["runs", "lite", "mix", "fast", "strong", "auto"]
e, d, out, files, bad = collections.defaultdict(int), collections.defaultdict(int), {}, collections.defaultdict(set), []
for r in rows:
    name = r[3]
    for p in P:
        if name.endswith("-" + p):
            b = name[: -len(p) - 1]; break
    else:
        continue
    if r[6] != "ok": bad.append((name, r[2], r[6]))
    e[(b, p)] += int(r[8]); d[(b, p)] += int(r[13]); out[(b, p, r[2])] = int(r[5]); files[(b, p)].add(r[2])
bins = sorted({k[0] for k in e})
ref = "p4j-r7" if "p4j-r7" in bins else base
for p in P:
    if (base, p) not in e: continue
    print("%s (%d files)" % (p, len(files[(base, p)])))
    for b in bins:
        if (b, p) not in e: continue
        same = all(out.get((b, p, f)) == out.get((ref, p, f)) for f in files[(b, p)])
        cmpto = base if b != base else None
        de = "" if cmpto is None else " %+.2f%%" % (100.0 * (e[(b, p)] / e[(base, p)] - 1))
        dd = "" if cmpto is None else " %+.2f%%" % (100.0 * (d[(b, p)] / d[(base, p)] - 1))
        print("  %-15s enc %14d%-8s dec %14d%-8s sizes %s" % (b, e[(b, p)], de, d[(b, p)], dd, "same" if same else "DIFFER"))
if bad: print("NOT OK:", bad)
