#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane DC): new file, test only. Totals of pw_dc.py rows: per codec the sum over files of the
# median wall times (encode, decode), on the 30 files and the 29 without corpus-grp3.bzip2.zip, the change against
# p4j-r7c of the same preset (and against c18 for fast), and the maxima of ru_maxrss over files.
#   pwsum.py ROWS.tsv
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])][1:]
c = collections.defaultdict(dict)
for r in rows:
    c[r[1]][r[0].rsplit("/", 1)[-1]] = (float(r[8]), float(r[15]), int(r[10]), int(r[17]))
def tot(k, keep, i): return sum(v[i] for f, v in c[k].items() if keep(f))
a30 = lambda f: True; a29 = lambda f: f != "corpus-grp3.bzip2.zip"
print("codec\tenc30 s\tdec30 s\tenc29 s\tdec29 s\tvs base dec29\tvs c18 dec29\tdec rss max KiB")
for k in c:
    ref = k.replace("p4j-dc", "p4j-r7c").replace("-aa", "")
    d29 = tot(k, a29, 1)
    vb = "%+.2f%%" % (100 * (d29 / tot(ref, a29, 1) - 1)) if ref in c and ref != k else ""
    vc = "%+.2f%%" % (100 * (d29 / tot("c18", a29, 1) - 1)) if "c18" in c and "fast" in k else ""
    print("%s\t%.3f\t%.3f\t%.3f\t%.3f\t%s\t%s\t%d" % (k, tot(k, a30, 0), tot(k, a30, 1), tot(k, a29, 0), d29, vb, vc,
                                                     max(v[3] for v in c[k].values()) // 1024))
