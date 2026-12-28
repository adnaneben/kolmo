#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only. Runs the guard probe (guard2, frame.c's code) on every input
# of a list and scores its planned block count against oracle labels: keep = one block (p4j-sf's frame), split = two.
# "both" labels count as right either way. Prints every error, the counts and the slowest guard times.
#   python3 -I evalc.py GUARD2 ORACLE.tsv LIST.tsv OUT.tsv      (LIST: name TAB path; OUT: the probe's lines by name)
import sys, subprocess
from concurrent.futures import ThreadPoolExecutor
G, ORA, LST, OUT = sys.argv[1:5]
lab = {}
for l in open(ORA):
    c = l.rstrip("\n").split("\t")
    if c[0] != "name": lab[c[0]] = (c[2], c[3], c[8])
paths = [l.rstrip("\n").split("\t") for l in open(LST)]
def run(np):
    r = subprocess.run([G, np[1]], capture_output=True, text=True, check=True)
    return np[0], r.stdout.split()
with ThreadPoolExecutor(2) as ex: res = list(ex.map(run, paths))
n = {"ok": 0, "FS": 0, "FK": 0}
with open(OUT, "w") as f:
    for nm, v in res:
        f.write(nm + "\t" + " ".join(v) + "\n")
        if nm not in lab or len(v) < 12: continue
        L = lab[nm]; keep = v[3] == "1"
        if L[0] == "both": tag = "ok"
        else: tag = "ok" if (L[0] == "keep") == keep else ("FS" if L[0] == "keep" else "FK")
        n[tag] += 1
        if tag != "ok":
            print("%-3s %-40s %-5s %8s laneL %s keep %s est %6.2f%% own64 %s b0 %s b1 %s b8 %s late %s | %s" % (
                tag, nm[:40], L[0], L[1], v[2], v[4], 100 * float(v[5]), v[6], v[7], v[8], v[9], v[10], L[2][:40]))
print(n)
t = sorted(((float(v[11]), nm) for nm, v in res if len(v) >= 12), reverse=True)[:6]
print("slowest ms:", " ".join("%s %.1f" % (nm, ms) for ms, nm in t))
