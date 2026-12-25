#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. The 16 KiB text pages an encode's executed functions cover,
# per stage binary: for every (file, policy) set of encfuncs.sh (functions with a count above zero), the pages of
# __text spanned by those functions' symbols in each binary (nm -n; a function's span is up to the next symbol). The
# measured ru_maxrss steps (stagesum.py) are then compared with the predicted page steps per cell, and every step's
# page changes are attributed to the functions that bring a page in (the only executed function on a page that the
# previous binary's set did not cover) or take one out.
#   textpages.py FUNCSDIR PEAKS.tsv BIN...         (BIN: paths, in chain order)
import os, re, subprocess, sys, collections
PAGE = 16384
fd, peaks, bins = sys.argv[1], sys.argv[2], sys.argv[3:]
def layout(b):
    out = subprocess.run(["nm", "-n", b], capture_output=True, text=True).stdout.split("\n")
    s = [(int(p[0], 16), p[2]) for p in (l.split() for l in out) if len(p) == 3 and p[1] in "tT"]
    r = {}
    for i, (a, n) in enumerate(s):
        z = s[i + 1][0] - a if i + 1 < len(s) else 4
        r[n[1:]] = (a - 0x100000000) // PAGE, (a - 0x100000000 + z - 1) // PAGE
    return r
L = {os.path.basename(b): layout(b) for b in bins}
names = [os.path.basename(b) for b in bins]
sets = {}
for f in os.listdir(fd):
    m = re.match(r"funcs-(.*)-p(\d+)\.txt$", f)
    if m: sets[(m[1], int(m[2]))] = [l.strip() for l in open(os.path.join(fd, f)) if l.strip()]
def pages(b, fs):
    pg = collections.defaultdict(list)
    for fn in fs:
        if fn in L[b]:
            p0, p1 = L[b][fn]
            for p in range(p0, p1 + 1): pg[p].append(fn)
    return pg
mn = {}
for l in open(peaks):
    f, p, side, t, b, k, rss, fp = l.rstrip("\n").split("\t")
    key = (f, int(p), b); mn[key] = min(mn.get(key, 1 << 62), int(rss))
print("predicted text pages of the executed functions vs measured ru_maxrss (min over runs), per step; cells:", len(sets))
bring = collections.defaultdict(collections.Counter)
for a, b in zip(names, names[1:]):
    agree = tot = 0; pd = collections.Counter(); md = collections.Counter()
    for (f, p), fs in sets.items():
        pa, pb = pages(a, fs), pages(b, fs)
        dp = len(pb) - len(pa)
        if (f, p, a) not in mn or (f, p, b) not in mn: continue
        dm = (mn[(f, p, b)] - mn[(f, p, a)]) // 1024
        tot += 1; agree += (dm == 16 * dp); pd[dp] += 1; md[dm // 16] += 1
        # attribution: functions alone on a page new in b, or alone on a page that a had and b lost
        for pg, fl in pb.items():
            if pg not in pa and len(fl) <= 2: bring[(a, b)]["+" + "/".join(sorted(fl))] += 1
        for pg, fl in pa.items():
            if pg not in pb and len(fl) <= 2: bring[(a, b)]["-" + "/".join(sorted(fl))] += 1
    print("  %-11s -> %-11s predicted page change %s; measured (16 KiB units) %s; cells where they agree %d of %d" %
          (a, b, dict(sorted(pd.items())), dict(sorted(md.items())), agree, tot))
for p in sorted({k[1] for k in sets}):
    allf = sorted({fn for (f, q), fs in sets.items() if q == p for fn in fs})
    print("  p%d union of executed functions: pages %s" % (p, "  ".join("%s %d" % (b, len(pages(b, allf))) for b in names)))
print("pages entered (+) or left (-) whose only executed functions (one or two) are named, top 6 per step (cells):")
for k, c in bring.items():
    print("  %s -> %s: %s" % (k[0], k[1], "; ".join("%s %d" % x for x in c.most_common(6))))
