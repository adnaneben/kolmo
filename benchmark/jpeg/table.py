#!/usr/bin/env python3
"""Totals per tool from compare.py rows and run.py rows (stdlib; run with python3 -I).

  python3 -I benchmark/jpeg/table.py <compare rows.tsv> [name=<run.py rows.tsv>:<set> ...] [-v]

Only files that every listed tool has a row for are counted, per set. A tool that failed or grew a file counts the
file at its original size (what a caller that keeps the smaller coding would store).
"""
import collections, sys

def main():
    rows = collections.defaultdict(dict); orig = {}
    for l in open(sys.argv[1]):
        st, name, tool, o, z = l.rstrip("\n").split("\t")
        rows[tool][(st, name)] = int(z); orig[(st, name)] = int(o)
    verbose = "-v" in sys.argv
    for a in sys.argv[2:]:
        if a == "-v": continue
        tool, rest = a.split("=", 1); path, st = rest.rsplit(":", 1)
        for l in open(path):
            p = l.rstrip("\n").split("\t")
            rows[tool][(st, p[0])] = int(p[2]); orig[(st, p[0])] = int(p[1])
    tools = sorted(rows)
    for st in ("dev", "holdout"):
        keys = [k for k in orig if k[0] == st and all(k in rows[t] for t in tools)]
        if not keys: continue
        o = sum(orig[k] for k in keys)
        print("%s: %d files, original %d bytes" % (st, len(keys), o))
        for t in tools:
            z = sum(rows[t][k] if 0 < rows[t][k] < orig[k] else orig[k] for k in keys)
            print("  %-10s %10d  %6.2f%%" % (t, z, 100.0 * z / o))
        if verbose:
            for k in sorted(keys):
                print("    %-50s %8d " % (k[1][:50], orig[k]) + " ".join("%s %.1f" % (t, 100.0 * (rows[t][k] or orig[k]) / orig[k]) for t in tools))

main()
