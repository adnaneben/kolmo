#!/usr/bin/env python3
"""Sizes of kjpg_tool on a corpus set (stdlib; run with python3 -I). No timing.

  python3 -I benchmark/jpeg/run.py <kjpg_tool> <corpus dir> <set> [rows.tsv]

Prints the total bytes (a file that is not coded counts as its own size), the number of files not coded or
mismatching, and with a research build the bytes per part of the model. One process at a time.
"""
import os, subprocess, sys

def main():
    tool, corpus, st = sys.argv[1], sys.argv[2], sys.argv[3]
    d = os.path.join(corpus, st)
    files = sorted(os.path.join(d, f) for f in os.listdir(d))
    rows = []
    for i in range(0, len(files), 16):
        r = subprocess.run([tool, "t"] + files[i:i + 16], capture_output=True, text=True)
        if r.returncode not in (0, 3):
            sys.exit("tool failed: %d %s" % (r.returncode, r.stderr[-400:]))
        rows += [l.split("\t") for l in r.stdout.splitlines()]
    orig = sum(int(r[1]) for r in rows)
    out = sum(int(r[2]) if int(r[2]) and int(r[2]) < int(r[1]) else int(r[1]) for r in rows)
    codedo = sum(int(r[1]) for r in rows if int(r[2]))
    codedz = sum(int(r[2]) for r in rows if int(r[2]))
    nc = [r[0] for r in rows if not int(r[2])]
    bad = [r[0] for r in rows if r[3] != "ok"]
    early = [r[0] for r in rows if int(r[2]) and int(r[4]) & 2]
    print("%s: files %d  orig %d  kjpg %d  (%.2f%%)  coded files only: %d -> %d (%.2f%%)" % (st, len(rows), orig, out, 100.0 * out / orig, codedo, codedz, 100.0 * codedz / max(codedo, 1)))
    print("not coded %d (%d bytes)  early stop %d  mismatch %d" % (len(nc), orig - codedo, len(early), len(bad)))
    if rows and len(rows[0]) > 5:
        names = ["meta", "nz77", "interior", "isign", "ecount", "edge", "esign", "dc"]
        print("  ".join("%s %d" % (names[i], sum(float(r[5 + i]) for r in rows)) for i in range(8)))
    if bad: print("MISMATCH:", bad)
    if len(sys.argv) > 4:
        with open(sys.argv[4], "w") as f:
            for r in rows: f.write("\t".join(r) + "\n")

main()
