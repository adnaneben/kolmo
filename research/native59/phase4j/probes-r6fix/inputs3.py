#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, test only. The input sets of lane R6FIX, one module for every script:
#   tune  lane G2's tuning set (186: lane RF's sets and RF-verify's 38; probes-g2/logs/oracle-tune.tsv, generated as
#         probes-g2/mktune.py does);
#   held  lane G2's held-out set (74, probes-g2/heldgen.py), now seen;
#   oos   the R6 frames verifier's 51 inputs (claude/p4j-r6-verify-frames verify-r6f/oosgen.py, copied to scratch by
#         get_oosgen()); its 52nd, vgen:rel_fastq_seqonly_44M, is in tune;
#   ho    this lane's held-out set (probes-r6fix/hogen.py; looked at only once the guard is frozen).
# make(set, name, dir) writes the input (or returns the panel / degenerate file's path) and says whether to delete it.
#   python3 -I inputs3.py SET          prints the names
import os, sys, subprocess
HERE = os.path.dirname(os.path.abspath(__file__)); H = os.path.dirname(HERE)
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
SCR = "/private/tmp/claude-501/s/022577916842/scratchpad/"
GEN = {"vgen": SCR + "rf/gen/vgen.py", "own": SCR + "rf/gen/owngen.py", "new": H + "/probes-rf/newgen.py",
       "my": SCR + "g2/mygen.py"}
OOSGEN = SCR + "r6fix/oosgen.py"
WT = "/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_bd13c7e7-6f2-1"

def get_oosgen():
    if not os.path.exists(OOSGEN):
        src = subprocess.run(["git", "-C", WT, "show", "claude/p4j-r6-verify-frames:research/native59/phase4j/verify-r6f/oosgen.py"],
                             capture_output=True, check=True).stdout
        os.makedirs(os.path.dirname(OOSGEN), exist_ok=True); open(OOSGEN, "wb").write(src)
    return OOSGEN

def names(s):
    if s == "tune":
        return [l.split("\t")[0] for l in open(H + "/probes-g2/logs/oracle-tune.tsv").read().split("\n")[1:] if l.strip()]
    if s in ("held", "oos", "ho"):
        g = {"held": H + "/probes-g2/heldgen.py", "oos": get_oosgen(), "ho": HERE + "/hogen.py"}[s]
        out = subprocess.run([sys.executable, "-I", g, "list"], capture_output=True, text=True, check=True).stdout
        return [l.split()[0] for l in out.split("\n") if l.strip()]
    raise ValueError(s)

_panel = None
def make(s, name, d):
    global _panel
    f = os.path.join(d, "in")
    if s == "held": cmd = [H + "/probes-g2/heldgen.py", name, f]
    elif s == "oos": cmd = [get_oosgen(), name, f]
    elif s == "ho": cmd = [HERE + "/hogen.py", name, f]
    else:
        kind, _, rest = name.partition(":")
        if kind == "panel":
            if _panel is None:
                _panel = {os.path.basename(l.split("\t")[3].strip()): l.split("\t")[3].strip()
                          for l in open(V + "levels-speed-20261216/files.tsv") if l.count("\t") >= 3}
            return _panel[rest], False
        if kind == "file": return SCR + "vrf/degen/" + rest, False
        if kind == "diffgen": cmd = [H + "/probes-r4f/diffgen.py", rest, f]
        elif kind in GEN: cmd = [GEN[kind], rest, f]
        elif kind == "r4fv":
            k, m = rest.rsplit("_", 1); cmd = [SCR + "rf/gen/r4fgen.py", k, str(int(m[:-1]) << 20), f]
        elif name == "four16": cmd = [H + "/probes-p/mk64.py", "four16", f]
        elif name == "wa": cmd = [H + "/probes-p/mk64.py", "wa-67108864", f]
        else: raise ValueError(name)
    subprocess.run([sys.executable, "-I"] + cmd, check=True, capture_output=True)
    return f, True

if __name__ == "__main__":
    print("\n".join(names(sys.argv[1])))
