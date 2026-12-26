#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Sums of lane BF's bench.py rows per preset: encode and decode
# cycles and instructions over the files present for all three arms, p4j-bf against p4j-r7c and the A/A arm p4j-bf-aa
# against p4j-bf; output sizes must be equal; the largest encode footprint per arm (bench.py's e_mem). Per-file encode
# cycle ratios bf/r7c for the presets in $FILES_FOR (default lite fast).
#   bsum_bf.py ROWS.tsv...
import sys, os, collections
P = ["runs", "lite", "mix", "fast", "strong", "auto"]
for fn in sys.argv[1:]:
    rows = [l.rstrip("\n").split("\t") for l in open(fn) if l.strip()]
    hdr = rows[0]; rows = [dict(zip(hdr, r)) for r in rows[1:] if r[0] != "family"]
    by = collections.defaultdict(dict)
    for r in rows:
        by[r["codec"]][r["file"]] = r
    print("== %s" % os.path.basename(fn))
    print("%-7s %5s  %10s %10s  %8s %8s  %8s %8s  %10s %10s  %s" % ("preset", "files", "enc Gc r7c", "enc Gc bf", "bf/r7c", "A/A", "dec bf", "dec A/A",
                                                                 "enc i bf", "dec i bf", "sizes; max e_mem r7c/bf KiB"))
    for p in P:
        a, b, c = by.get("p4j-r7c-" + p, {}), by.get("p4j-bf-" + p, {}), by.get("p4j-bf-aa-" + p, {})
        fs = sorted(set(a) & set(b) & set(c))
        if not fs: continue
        s = lambda d, k: sum(float(d[f][k]) for f in fs)
        same = all(a[f]["out"] == b[f]["out"] == c[f]["out"] for f in fs)
        mx = lambda d: max(int(d[f]["e_mem"]) for f in fs) // 1024
        print("%-7s %5d  %10.3f %10.3f  %+7.2f%% %+7.2f%%  %+7.2f%% %+7.2f%%  %+9.2f%% %+9.2f%%  %s; %d/%d" % (
            p, len(fs), s(a, "e_cyc") / 1e9, s(b, "e_cyc") / 1e9, 100 * (s(b, "e_cyc") / s(a, "e_cyc") - 1),
            100 * (s(c, "e_cyc") / s(b, "e_cyc") - 1), 100 * (s(b, "d_cyc") / s(a, "d_cyc") - 1),
            100 * (s(c, "d_cyc") / s(b, "d_cyc") - 1), 100 * (s(b, "e_instr") / s(a, "e_instr") - 1),
            100 * (s(b, "d_instr") / s(a, "d_instr") - 1), "same" if same else "SIZES DIFFER", mx(a), mx(b)))
    for p in os.environ.get("FILES_FOR", "lite fast").split():
        a, b, c = by.get("p4j-r7c-" + p, {}), by.get("p4j-bf-" + p, {}), by.get("p4j-bf-aa-" + p, {})
        fs = sorted(set(a) & set(b) & set(c))
        if not fs: continue
        print("-- %s per file: enc cycles bf/r7c-1, aa/bf-1, enc instr bf-r7c per input byte" % p)
        for f in fs:
            n = float(a[f]["in"])
            print("   %-44.44s %+7.2f%% %+7.2f%%  %+6.2f i/B" % (os.path.basename(f), 100 * (float(b[f]["e_cyc"]) / float(a[f]["e_cyc"]) - 1),
                                                       100 * (float(c[f]["e_cyc"]) / float(b[f]["e_cyc"]) - 1),
                                                       (float(b[f]["e_instr"]) - float(a[f]["e_instr"])) / n))
