#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): new file, not Codex code. Thread 0's one-thread time in the integer levels of the block
# sorts, per SA-IS stage, from the timeline runs of probes-il/tl_il.sh (lane E1's probe; probes-e1/tl.py's analyse()).
# For every input file the run (.r<k>) with the smallest encode wall is used (as lanes/E1.md); then the stage times of
# levels 1 and deeper (".one": outside the team's crew runs, plus one-thread windows) are summed over the files, in ms.
#   tlsum.py DIR [TAG]      DIR holds <file>.p<policy>.t<threads>.r<k>.c.tsv; TAG selects e.g. "p10.t4" (default)
# Measurement only.
import sys, os, glob, collections
# tl.py runs main() when loaded; its functions are taken without that call
import types  # noqa: E402
tl = types.ModuleType("tl")
_src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "probes-e1", "tl.py")).read()
exec(compile(_src.replace("\nmain()\n", "\n"), "tl.py", "exec"), tl.__dict__)

PST = tl.PST
d = sys.argv[1]
tag = sys.argv[2] if len(sys.argv) > 2 else "p10.t4"
runs = collections.defaultdict(list)
for p in glob.glob(os.path.join(d, "*.%s.r*.c.tsv" % tag)):
    b = os.path.basename(p)
    f = b[:b.index("." + tag + ".")]
    runs[f].append(p)
tot = collections.defaultdict(float)
per = {}
for f in sorted(runs):
    best = None
    for p in runs[f]:
        r, ev, tasks = tl.analyse(p)
        if best is None or r["wall"] < best["wall"]: best = r
    per[f] = best
    for k, v in best.items():
        tot[k] += v
print("files %d, tag %s; wall sum %.1f ms" % (len(per), tag, tot["wall"] / 1e6))
print("%-10s %9s %9s %9s %9s" % ("stage", "L1+ one", "L1+ tot", "L0 one", "L0 tot"))
s1 = s2 = s3 = s4 = 0.0
for st in PST:
    one = sum(tot.get("sort.L%d.%s.one" % (l, st), 0.0) for l in (1, 2, 3)) / 1e6
    al = sum(tot.get("sort.L%d.%s.tot" % (l, st), 0.0) for l in (1, 2, 3)) / 1e6
    o0 = tot.get("sort.L0.%s.one" % st, 0.0) / 1e6
    a0 = tot.get("sort.L0.%s.tot" % st, 0.0) / 1e6
    s1 += one; s2 += al; s3 += o0; s4 += a0
    print("%-10s %9.1f %9.1f %9.1f %9.1f" % (st, one, al, o0, a0))
print("%-10s %9.1f %9.1f %9.1f %9.1f" % ("sum", s1, s2, s3, s4))
if os.environ.get("TL_PERFILE"):
    for f in sorted(per):
        r = per[f]
        one = sum(v for k, v in r.items() if k.startswith("sort.L") and not k.startswith("sort.L0") and k.endswith(".one"))
        print("%-40s wall %8.1f  L1+ one %7.1f" % (f[:40], r["wall"] / 1e6, one / 1e6))
