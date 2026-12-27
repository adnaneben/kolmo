#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only. Tables of bytes_sq.py rows on the generated sets (arms r9 =
# bench/bin/p4j-r9 and o1m = the 1 MiB oracle; policies 9 mix and 10 fast): per set and preset the inputs, round
# trips, total bytes, the change o1m vs r9 (bytes, encode / decode instructions), how many inputs change at all,
# the largest relative rises and falls.
#   python3 setsana_sq.py sets.tsv
import sys, collections
POL = {"9": "mix", "10": "fast"}
R = collections.defaultdict(dict)
for l in open(sys.argv[1]):
    if not l.strip(): continue
    s, nm, n, arm, p, z, ei, di, er, dr, rt = l.rstrip("\n").split("\t")
    R[(s, POL[p])][(nm, arm)] = (int(n), int(z), int(ei), int(di), rt)
print("| set | preset | inputs (both arms) | rt | MB | bytes r9 | o1m - r9 | inputs changed | larger / smaller | enc i/B | dec i/B | largest rise | largest fall |")
print("|---|---|---:|---|---:|---:|---:|---:|---|---|---|---|---|")
allt = collections.defaultdict(lambda: [0, 0, 0, 0, 0, 0, 0, 0, 0])
for (s, pr) in sorted(R):
    D = R[(s, pr)]
    names = sorted({nm for nm, a in D if (nm, "r9") in D and (nm, "o1m") in D})
    ok = all(D[(nm, a)][4] == "ok" for nm in names for a in ("r9", "o1m"))
    n = sum(D[(nm, "r9")][0] for nm in names)
    zr = sum(D[(nm, "r9")][1] for nm in names); zo = sum(D[(nm, "o1m")][1] for nm in names)
    er = sum(D[(nm, "r9")][2] for nm in names); eo = sum(D[(nm, "o1m")][2] for nm in names)
    dr = sum(D[(nm, "r9")][3] for nm in names); do = sum(D[(nm, "o1m")][3] for nm in names)
    ch = [(D[(nm, "o1m")][1] / D[(nm, "r9")][1] - 1, nm) for nm in names if D[(nm, "o1m")][1] != D[(nm, "r9")][1]]
    up = sum(1 for c in ch if c[0] > 0); dn = len(ch) - up
    mx = max(ch) if ch else (0, "-"); mn = min(ch) if ch else (0, "-")
    print("| %s | %s | %d | %s | %.0f | %s | %+d (%+.3f%%) | %d | %d / %d | %+.2f%% | %+.2f%% | %+.2f%% %s | %+.2f%% %s |" % (
        s, pr, len(names), "ok" if ok else "FAIL", n / 1e6, format(zr, ","), zo - zr, 100 * (zo / zr - 1), len(ch), up, dn,
        100 * (eo / er - 1), 100 * (do / dr - 1), 100 * mx[0], mx[1][:28], 100 * mn[0], mn[1][:28]))
    t = allt[pr]
    for i, v in enumerate((len(names), n, zr, zo, er, eo, dr, do, len(ch))): t[i] += v
for pr, t in sorted(allt.items()):
    print("| **all** | %s | %d | | %.0f | %s | %+d (%+.3f%%) | %d | | %+.2f%% | %+.2f%% | | |" % (
        pr, t[0], t[1] / 1e6, format(t[2], ","), t[3] - t[2], 100 * (t[3] / t[2] - 1), t[8], 100 * (t[5] / t[4] - 1), 100 * (t[7] / t[6] - 1)))
