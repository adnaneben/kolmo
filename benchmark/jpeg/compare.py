#!/usr/bin/env python3
"""Bytes per tool on the JPEG corpus, one thread each, no timing (stdlib; run with python3 -I).

  python3 -I benchmark/jpeg/compare.py <corpus dir> <rows.tsv> name=command ...

Each command is a shell line with {in} and {out}; the size of {out} is recorded (0 when the tool fails or writes
nothing). Rows already in rows.tsv (set, file, tool) are kept, so the run can be resumed and tools added later.
One process at a time. Example tools:
  kolmo9='kolmo -9 -T1 -q -f -o {out} {in}'   paq8px8='paq8px -8 {in} {out}'
  cjxl='cjxl {in} {out} --lossless_jpeg=1 --num_threads=0 --quiet'
"""
import os, subprocess, sys, tempfile

def main():
    corpus, rows = sys.argv[1], sys.argv[2]
    tools = [a.split("=", 1) for a in sys.argv[3:]]
    have = set()
    if os.path.exists(rows):
        with open(rows) as f:
            for l in f:
                p = l.rstrip("\n").split("\t")
                if len(p) >= 5: have.add((p[0], p[1], p[2]))
    tmp = tempfile.mkdtemp(prefix="kjpgcmp")
    with open(rows, "a") as f:
        for st in ("dev", "holdout"):
            d = os.path.join(corpus, st)
            for name in sorted(os.listdir(d)):
                src = os.path.join(d, name)
                for tool, cmd in tools:
                    if (st, name, tool) in have: continue
                    out = os.path.join(tmp, "o")
                    for g in os.listdir(tmp): os.remove(os.path.join(tmp, g))
                    r = subprocess.run(cmd.replace("{in}", src).replace("{out}", out), shell=True, capture_output=True)
                    cand = [os.path.join(tmp, g) for g in os.listdir(tmp)]
                    z = os.path.getsize(cand[0]) if len(cand) == 1 and r.returncode == 0 else 0
                    f.write("%s\t%s\t%s\t%d\t%d\n" % (st, name, tool, os.path.getsize(src), z)); f.flush()
    for g in os.listdir(tmp): os.remove(os.path.join(tmp, g))
    os.rmdir(tmp)

main()
