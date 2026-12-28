#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only. Tables of SQ's slot-2 bench.py rows: per session and arm the
# 30-file (and 29-file, without corpus-grp3.bzip2.zip) output bytes, encode / decode cycles per input byte and
# instructions per byte, the change against the same preset's p4j-r9 arm (p4j-sq-fast and the A/A p4j-r9-aa-fast against
# p4j-r9-fast), the mean of the two sessions, and the maximum peak footprint (bench.py's e_mem / d_mem).
#   python3 rowsana_sq.py ROWS1.tsv ROWS2.tsv
import sys, os
ZIP = "corpus-grp3.bzip2.zip"
def load(p):
    R = {}
    L = open(p).read().split("\n")
    h = L[0].split("\t")
    for l in L[1:]:
        if not l.strip(): continue
        r = dict(zip(h, l.split("\t")))
        R[(r["codec"], os.path.basename(r["file"]))] = r
    return R
def base(c):
    return "p4j-r9-" + c.rsplit("-", 1)[1] if c.startswith("p4j-") else c
def tot(R, c, files):
    rs = [R[(c, f)] for f in files if (c, f) in R]
    if len(rs) != len(files): return None
    n = sum(int(r["in"]) for r in rs)
    return dict(n=n, out=sum(int(r["out"]) for r in rs), ec=sum(int(r["e_cyc"]) for r in rs) / n, dc=sum(int(r["d_cyc"]) for r in rs) / n,
                ei=sum(int(r["e_instr"]) for r in rs) / n, di=sum(int(r["d_instr"]) for r in rs) / n,
                em=max(int(r["e_mem"]) for r in rs) / 2 ** 20, dm=max(int(r["d_mem"]) for r in rs) / 2 ** 20,
                ok=all(r["rt"] == "ok" for r in rs))
Ss = [load(p) for p in sys.argv[1:]]
arms = []
for (c, f) in Ss[0]:
    if c not in arms: arms.append(c)
files30 = sorted({f for (c, f) in Ss[0]})
files29 = [f for f in files30 if f != ZIP]
for label, files in (("30 files", files30), ("29 files", files29)):
    print("### %s\n" % label)
    print("| arm | bytes | enc c/B (per session) | vs r9 (per session) mean | dec c/B (per session) | vs r9 (per session) mean | enc / dec i/B | max footprint enc / dec MiB | rt |")
    print("|---|---:|---|---|---|---|---|---|---|")
    for c in arms:
        T = [tot(R, c, files) for R in Ss]
        Bt = [tot(R, base(c), files) for R in Ss]
        if any(t is None for t in T): continue
        def ch(k):
            if c == base(c) or any(b is None for b in Bt): return "-"
            v = [100 * (t[k] / b[k] - 1) for t, b in zip(T, Bt)]
            return "%s -> **%+.2f%%**" % (" / ".join("%+.2f" % x for x in v), sum(v) / len(v))
        print("| %s | %s | %s | %s | %s | %s | %.1f / %.1f | %.1f / %.1f | %s |" % (
            c, format(T[0]["out"], ","), " / ".join("%.2f" % t["ec"] for t in T), ch("ec"),
            " / ".join("%.2f" % t["dc"] for t in T), ch("dc"), T[0]["ei"], T[0]["di"], max(t["em"] for t in T),
            max(t["dm"] for t in T), "ok" if all(t["ok"] for t in T) else "FAIL"))
    print()
