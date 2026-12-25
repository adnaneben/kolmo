# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code; an integration helper kept as a record (scratch paths as used).
# peaksum.py panelpeaks.txt: maximum over the panel of max RSS and footprint per (op, policy, threads, binary), with
# the file that sets it; plus per-file rows for files where p4j-r5 differs from p4j-sf by more than 0.25 MiB.
import sys, re, collections
mx = collections.defaultdict(lambda: (0, 0, "", ""))
per = []
for l in open(sys.argv[1]):
    if not l.startswith(("c ", "d ")): continue
    op, f, pol, thr = l.split()[:4]
    vals = re.findall(r"(\S+) rss ([\d.]+) fp ([\d.]+)", l)
    row = {}
    for b, rss, fp in vals:
        rss, fp = float(rss), float(fp); row[b] = (rss, fp)
        k = (op, pol, thr, b); cur = mx[k]
        mx[k] = (max(cur[0], rss), max(cur[1], fp), f if rss > cur[0] else cur[2], f if fp > cur[1] else cur[3])
    if "p4j-sf" in row and "p4j-r5" in row and abs(row["p4j-r5"][1] - row["p4j-sf"][1]) > 0.25:
        per.append("%s %s %s %s: fp sf %.2f -> r5 %.2f (%+.2f)%s" % (op, pol, thr, f, row["p4j-sf"][1], row["p4j-r5"][1],
                   row["p4j-r5"][1] - row["p4j-sf"][1], "  t %.2f" % row["p4j-t"][1] if "p4j-t" in row else ""))
print("op pol thr binary | max RSS MiB (file) | max footprint MiB (file)")
for k in sorted(mx):
    v = mx[k]; print("%s %s %s %-7s | %7.2f (%s) | %7.2f (%s)" % (*k, v[0], v[2], v[1], v[3]))
print("\nfiles where p4j-r5's footprint differs from p4j-sf's by more than 0.25 MiB:")
print("\n".join(per))
