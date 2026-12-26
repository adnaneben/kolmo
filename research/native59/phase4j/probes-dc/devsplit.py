#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane DC): new file, test only. Splits devdec.py rows (min over rounds per file) into the 12 files
# that take the fused links path at one thread and the 17 others (29-file set), against the first arm; the largest
# files one by one.
#   devsplit.py ROWS.tsv BASE ARM...
import collections, sys
FUSED = {"webster", "akiyo_cif.y4m", "owid_co2.db", "SRR835775.fastq", "users_noindex_16k.db", "tar__canterbury",
         "genomics__srr835775", "loghub_all.log", "ooffice", "exe__ooffice-x86", "sys_69071005_AppleGothic.ttf.ttf",
         "owid_co2.uncompressed.feather"}
rows, base, arms = sys.argv[1], sys.argv[2], sys.argv[3:]
r = collections.defaultdict(list); n = {}
for l in open(rows):
    c = l.rstrip("\n").split("\t")
    r[(c[0], c[2])].append(int(c[5])); n[c[0]] = int(c[1])
def tot(arm, keep):
    fs = [f for f in n if keep(f)]
    return sum(min(r[(f, arm)]) for f in fs) / sum(n[f] for f in fs)
for name, keep in (("fused12", lambda f: f in FUSED), ("other17", lambda f: f not in FUSED and f != "corpus-grp3.bzip2.zip")):
    b = tot(base, keep)
    print(name, "%s %.2f c/B" % (base, b), " ".join("%s %+.2f%%" % (a, 100 * (tot(a, keep) / b - 1)) for a in arms))
for f in sorted(n, key=lambda f: -n[f])[:14]:
    b = min(r[(f, base)])
    print("%-36s %s %s" % (f[:36], " ".join("%s %+.2f%%" % (a, 100 * (min(r[(f, a)]) / b - 1)) for a in arms), "fused" if f in FUSED else ""))
