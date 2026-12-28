#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane T): new file, not Codex code. Summary of slices.tsv (step 0b): per file, scheme and preset,
# the k-slice total against the whole file (scheme "one"): bytes (minus 40 bytes per extra slice: container 24 +
# P4J header 16), encode and decode cycles (minus one 1 KiB process start-up per extra slice), and the largest
# per-slice peak footprint (MiB). Then the panel-level sums for lite of the 7 files.
#   python3 -I slices_sum.py slices.tsv
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1])][1:]
start = {r[4]: r for r in rows if r[0] == "startup-1KiB"}
agg = collections.OrderedDict()
for r in rows:
    if r[0] == "startup-1KiB": continue
    key = (r[0], r[2], r[4]); k = int(r[3])
    a = agg.setdefault(key, {"k": k, "n": int(r[1]), "out": 0, "ec": 0, "dc": 0, "efp": 0, "dfp": 0, "ei": 0})
    a["out"] += int(r[7]); a["ec"] += int(r[9]); a["dc"] += int(r[13]); a["ei"] += int(r[8])
    a["efp"] = max(a["efp"], int(r[10])); a["dfp"] = max(a["dfp"], int(r[14]))
M = 1048576
print("| file | scheme | k | preset | bytes | vs one | enc Mc | vs one | dec Mc | vs one | enc peak MiB | dec peak MiB |")
print("|---|---|---:|---|---:|---:|---:|---:|---:|---:|---:|---:|")
tot = collections.defaultdict(lambda: [0, 0, 0])
for (f, sch, p), a in agg.items():
    k = a["k"]; s = start[p]
    out = a["out"] - 40 * (k - 1)
    ec = a["ec"] - (k - 1) * int(s[9]); dc = a["dc"] - (k - 1) * int(s[13])
    o = agg[(f, "one", p)]
    if sch != "one" or True:
        print("| %s | %s | %d | %s | %d | %+.2f%% | %.0f | %+.1f%% | %.0f | %+.1f%% | %.1f | %.1f |" % (
            f[:24], sch, k, p, out, 100.0 * (out / o["out"] - 1), ec / 1e6, 100.0 * (ec / o["ec"] - 1), dc / 1e6,
            100.0 * (dc / o["dc"] - 1), a["efp"] / M, a["dfp"] / M))
    t = tot[(sch, p)]; t[0] += out - o["out"]; t[1] += ec - o["ec"]; t[2] += dc - o["dc"]
print()
print("Sums over the 7 files (a scheme that does not apply to a file, e.g. k2 below 32 MiB or a cap above n, counts as 'one'):")
print("| scheme | preset | bytes vs one | enc Mc vs one | dec Mc vs one |")
print("|---|---|---:|---:|---:|")
for (sch, p), t in tot.items():
    if sch != "one": print("| %s | %s | %+d | %+.0f | %+.0f |" % (sch, p, t[0], t[1] / 1e6, t[2] / 1e6))
