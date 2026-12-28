# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code; an integration helper kept as a record (scratch paths as used).
# Lane V's headline: integer levels (L1+) classify + recount, ns/B, stage_v (V sort.c) vs stage_v0 (p4j-sf sort.c),
# 3 rounds alternated, minimum per arm. Usage: vhead.py BIN_NEW BIN_OLD FILE...
import subprocess, sys, os
new, old = sys.argv[1], sys.argv[2]
def run(b, f):
    out = subprocess.run(["nice", "-n", "10", b, "1", f], capture_output=True, text=True).stdout.split("\n")
    hdr = None; tot = 0.0; whole = None
    for l in out:
        w = l.split()
        if not w: continue
        if w[0] == "level": hdr = w; continue
        if "best total" in l: whole = float(l.split("best total")[1].split()[0])
        if hdr and w[0].startswith("L") and w[0] != "L0":
            tot += float(w[hdr.index("classify")]) + float(w[hdr.index("recount")])
    return tot, whole
for f in sys.argv[3:]:
    a = {"old": [], "new": []}; t = {"old": [], "new": []}
    for r in range(3):
        for arm in (("old", "new") if r % 2 == 0 else ("new", "old")):
            v, w = run(old if arm == "old" else new, f); a[arm].append(v); t[arm].append(w)
    print("%-36s int-levels classify+recount old %.2f new %.2f ns/B | whole sort old %.2f new %.2f ns/B | load %.1f" % (
        os.path.basename(f)[:36], min(a["old"]), min(a["new"]), min(t["old"]), min(t["new"]), os.getloadavg()[0]), flush=True)
