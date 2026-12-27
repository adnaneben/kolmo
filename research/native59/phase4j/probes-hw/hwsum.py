#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): new file, test only (after probes-dc/dcsum.py). Decode and encode cycles per byte of
# bench.py rows for lane HW's tables: per arm (p4j-r8-fast, p4j-hw-fast, p4j-hw-aa-fast, c18), the 30 files, the 29
# without corpus-grp3.bzip2.zip (F1-29), webster alone, lane DC's 12 fused-path files and the other 17 (column path),
# the change against p4j-r8-fast and against c18; per-file decode changes with -v.
#   hwsum.py ROWS.tsv [-v]
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])][1:]
FUSED = {"webster", "akiyo_cif.y4m", "owid_co2.db", "SRR835775.fastq", "users_noindex_16k.db", "tar__canterbury",
         "genomics__srr835775", "loghub_all.log", "ooffice", "exe__ooffice-x86", "sys_69071005_AppleGothic.ttf.ttf",
         "owid_co2.uncompressed.feather"}
d, e, n, mem = collections.defaultdict(dict), collections.defaultdict(dict), {}, collections.defaultdict(dict)
for r in rows:
    if r[6] != "ok": continue
    f = r[2].rsplit("/", 1)[-1]
    d[r[3]][f] = int(r[13]); e[r[3]][f] = int(r[8]); n[f] = int(r[4]); mem[r[3]][f] = int(r[14])
B = "p4j-r8-fast"
sets = {"30": lambda f: True, "29": lambda f: f != "corpus-grp3.bzip2.zip", "webster": lambda f: f == "webster",
        "fused12": lambda f: f in FUSED, "column17": lambda f: f not in FUSED and f != "corpus-grp3.bzip2.zip"}
for a in sorted(d, key=lambda a: (a != B, a)):
    cells = []
    for k, s in sets.items():
        fs = [f for f in d[B] if s(f) and f in d[a]]
        nb = sum(n[f] for f in fs)
        dc = sum(d[a][f] for f in fs) / nb; d0 = sum(d[B][f] for f in fs) / nb
        x = " vs c18 %+.2f%%" % (100 * (dc / (sum(d["c18"][f] for f in fs) / nb) - 1)) if "c18" in d and a != "c18" else ""
        cells.append("%s %.2f c/B %+.2f%%%s" % (k, dc, 100 * (dc / d0 - 1), x))
    fs = list(d[B]); nb = sum(n[f] for f in fs)
    ec = sum(e[a][f] for f in fs) / nb; e0 = sum(e[B][f] for f in fs) / nb
    print("%-16s dec: %s | enc 30 %.2f c/B %+.2f%% | dec peak max %.1f MB" % (a, " | ".join(cells), ec, 100 * (ec / e0 - 1), max(mem[a].values()) / 1e6))
if "-v" in sys.argv:
    for f in sorted(d[B], key=lambda f: -n[f]):
        print("  %-40s %10d %s" % (f, n[f], " ".join("%s %+.2f%%" % (a, 100 * (d[a][f] / d[B][f] - 1)) for a in sorted(d) if a != B and f in d[a])))
