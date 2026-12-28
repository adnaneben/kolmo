#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. Summary of the per-file encoder peaks (probes-m1/mem.py rows:
# max of 3 alternated encodes per file, policy, threads) of p4j-rf against p4j-r6: per policy and thread count the
# largest ru_maxrss and peak footprint over the 30 files, how many files are higher with p4j-r6 (by more than 1 MiB)
# and the largest per-file rise and fall; frames compared by sha prefix and size.
#   python3 -I peaks_r6.py final-encpeaks.tsv
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])][1:]
H = "file bin policy threads env in out sha e_wall e_rss e_fp e_ins d_rss d_fp e_cyc".split()
R = collections.defaultdict(dict)
for r in rows:
    d = dict(zip(H, r)); R[(d["policy"], d["threads"])].setdefault(d["file"], {})[d["bin"].rsplit("/", 1)[-1]] = d
M = 2 ** 20
print("| policy | T | files | max e_rss rf -> r6 MiB | max e_fp rf -> r6 MiB | files r6 > rf + 1 MiB (rss / fp) | largest rise rss / fp MiB | largest fall fp MiB | frames same |")
print("|---|---|---:|---|---|---|---|---|---|")
for (p, t) in sorted(R, key=lambda k: (int(k[1]), int(k[0]))):
    fs = R[(p, t)]; a = [(f, x["p4j-rf"], x["p4j-r6"]) for f, x in fs.items() if "p4j-rf" in x and "p4j-r6" in x]
    mr = lambda k, b: max(int(x[1 if b == 0 else 2][k]) for x in a) / M
    up = lambda k: sum(1 for _, o, n in a if int(n[k]) > int(o[k]) + M)
    rise = lambda k: max((int(n[k]) - int(o[k])) / M for _, o, n in a)
    fall = min((int(n["e_fp"]) - int(o["e_fp"])) / M for _, o, n in a)
    same = sum(1 for _, o, n in a if o["sha"] == n["sha"] and o["out"] == n["out"])
    print("| %s | %s | %d | %.1f -> %.1f | %.1f -> %.1f | %d / %d | %+.2f / %+.2f | %+.1f | %d/%d |" % (
        p, t, len(a), mr("e_rss", 0), mr("e_rss", 1), mr("e_fp", 0), mr("e_fp", 1), up("e_rss"), up("e_fp"),
        rise("e_rss"), rise("e_fp"), fall, same, len(a)))
