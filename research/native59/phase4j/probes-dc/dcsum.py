#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane DC): new file, test only. Decode (and encode) cycles per byte of bench.py rows for lane DC's
# tables: per preset and binary, the 30 files, the 29 without corpus-grp3.bzip2.zip (F1-29), webster alone, the
# fused-path files, and the change against BASE (p4j-r7c); per-file decode changes with -v.
#   dcsum.py ROWS.tsv [-v]
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])][1:]
verbose = "-v" in sys.argv
P = ["runs", "lite", "mix", "fast", "strong", "auto"]
FUSED = {"webster", "akiyo_cif.y4m", "owid_co2.db", "SRR835775.fastq", "users_noindex_16k.db", "tar__canterbury",
         "genomics__srr835775", "loghub_all.log", "ooffice", "exe__ooffice-x86", "sys_69071005_AppleGothic.ttf.ttf",
         "owid_co2.uncompressed.feather"}
d, e, n = collections.defaultdict(dict), collections.defaultdict(dict), {}
for r in rows:
    name = r[3]
    for p in P:
        if name.endswith("-" + p): b = name[: -len(p) - 1]; break
    else: continue
    f = r[2].rsplit("/", 1)[-1]
    d[(b, p)][f] = int(r[13]); e[(b, p)][f] = int(r[8]); n[f] = int(r[4])
sets = {"30": lambda f: True, "29": lambda f: f != "corpus-grp3.bzip2.zip", "webster": lambda f: f == "webster",
        "fused12": lambda f: f in FUSED, "unfused": lambda f: f not in FUSED and f != "corpus-grp3.bzip2.zip"}
for p in P:
    bins = sorted({b for (b, q) in d if q == p}, key=lambda b: (b != "p4j-r7c", b))
    if "p4j-r7c" not in bins: continue
    print(p)
    for b in bins:
        cells = []
        for k, s in sets.items():
            fs = [f for f in d[("p4j-r7c", p)] if s(f) and f in d[(b, p)]]
            nb = sum(n[f] for f in fs)
            dc = sum(d[(b, p)][f] for f in fs) / nb; d0 = sum(d[("p4j-r7c", p)][f] for f in fs) / nb
            cells.append("%s dec %.2f c/B %+.2f%%" % (k, dc, 100 * (dc / d0 - 1)))
        fs = list(d[("p4j-r7c", p)])
        nb = sum(n[f] for f in fs)
        ec = sum(e[(b, p)][f] for f in fs) / nb; e0 = sum(e[("p4j-r7c", p)][f] for f in fs) / nb
        print("  %-12s %s | 30 enc %.2f c/B %+.2f%%" % (b, " | ".join(cells), ec, 100 * (ec / e0 - 1)))
    if verbose:
        for f in sorted(d[("p4j-r7c", p)], key=lambda f: -n[f]):
            print("    %-40s %10d %s" % (f[:40], n[f], " ".join("%s %+.2f%%" % (b, 100 * (d[(b, p)][f] / d[("p4j-r7c", p)][f] - 1)) for b in bins if b != "p4j-r7c")))
