#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file, not Codex code. Tables of lane SC's pw_sc.py rows: sums of median walls (s) per
# arm on 30 and 29 files (29 = without corpus-grp3.bzip2.zip), base p4j-r9 vs p4j-sc per preset, the A/A arm and the
# rebuilt base, F2 (fast vs c18) twice (as measured / SC's saving added back = p4j-r9), and memory: the maximum over
# the files of ru_maxrss and footprint per arm, plus every file whose p4j-sc peak exceeds p4j-sc-b0's (fast) or
# p4j-r9's by more than 16 KiB.
#   python3 sc_pw_ana.py ROWS.tsv [ROWS2.tsv]     (two files: per-session values and their mean)
import sys, csv, os
ZIP = "corpus-grp3.bzip2.zip"
S = []
for p in sys.argv[1:]:
    d = {}
    for r in csv.DictReader(open(p), delimiter="\t"): d[(r["codec"], r["file"])] = r
    S.append(d)
def tot(d, c, k, z):
    return sum(float(r[k]) for (cc, f), r in d.items() if cc == c and not (z and f.endswith(ZIP)))
pc = lambda a, b: (a / b - 1) * 100
fmt = lambda v: " / ".join("%+.2f" % x for x in v)
print("## Walls (sum of per-file medians, s); change per session and mean\n")
print("| pair | set | enc A | enc B | enc change | dec A | dec B | dec change |\n|---|---|---:|---:|---|---:|---:|---|")
pairs = [("p4j-sc-%s vs p4j-r9-%s" % (p, p), "p4j-sc-" + p, "p4j-r9-" + p) for p in ("lite", "mix", "fast")]
pairs += [("A/A p4j-r9-aa-fast vs p4j-r9-fast", "p4j-r9-aa-fast", "p4j-r9-fast"),
          ("rebuilt base p4j-sc-b0-fast vs p4j-r9-fast", "p4j-sc-b0-fast", "p4j-r9-fast"),
          ("p4j-sc-fast vs p4j-sc-b0-fast", "p4j-sc-fast", "p4j-sc-b0-fast"),
          ("F2 as measured: p4j-sc-fast vs c18", "p4j-sc-fast", "c18"),
          ("F2 SC's saving added back: p4j-r9-fast vs c18", "p4j-r9-fast", "c18"),
          ("mix vs c18 (sc)", "p4j-sc-mix", "c18")]
for nm, a, b in pairs:
    for z, sn in ((False, "30"), (True, "29")):
        cells = []
        for k in ("e_med", "d_med"):
            A = [tot(d, a, k, z) for d in S]; B = [tot(d, b, k, z) for d in S]
            ch = [pc(A[i], B[i]) for i in range(len(S))]
            cells += ["%.3f" % (sum(A) / len(S)), "%.3f" % (sum(B) / len(S)), "**%+.2f%%** (%s)" % (sum(ch) / len(ch), fmt(ch))]
        print("| %s | %s | %s |" % (nm, sn, " | ".join(cells)))
print("\n## Peaks: maximum over the 30 files (MiB), max over sessions; ru_maxrss (footprint)\n")
arms = sorted({c for d in S for (c, f) in d})
for c in arms:
    v = [max(int(r[k]) for d in S for (cc, f), r in d.items() if cc == c) for k in ("e_rss", "e_fp", "d_rss", "d_fp")]
    print("- %s: enc %.2f (%.2f), dec %.2f (%.2f)" % (c, v[0] / 1048576, v[1] / 1048576, v[2] / 1048576, v[3] / 1048576))
print("\n## Per-file peak rises of p4j-sc (ru_maxrss, max over sessions) above 16 KiB\n")
for p in ("lite", "mix", "fast"):
    for ref in (["p4j-r9-" + p] + (["p4j-sc-b0-fast"] if p == "fast" else [])):
        for k in ("e_rss", "d_rss"):
            files = sorted({f for d in S for (c, f) in d})
            rises = []
            for f in files:
                a = max(int(d[("p4j-sc-" + p, f)][k]) for d in S if ("p4j-sc-" + p, f) in d)
                b = max(int(d[(ref, f)][k]) for d in S if (ref, f) in d)
                if a - b > 16384: rises.append("%s +%d KiB" % (os.path.basename(f)[:30], (a - b) // 1024))
            print("- p4j-sc-%s vs %s, %s: %s" % (p, ref, k, "; ".join(rises) if rises else "none"))
