#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): lite's 32-64 MiB sets: lane DW's frame sizes (probes-dw/logs/lite-{oos,ho}.tsv,
# r6fdiff.py rows, column 13 = NEW's frame bytes) against lane R6FIX's own rows for its final guard
# (probes-r6fix/logs/diff-oos.tsv, diff-ho*.tsv), per (input, thread count).
#   python3 -I litecmp.py
import os
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
def load(fn):
    d = {}
    for l in open(fn):
        f = l.rstrip("\n").split("\t")
        if len(f) > 13 and f[3].isdigit(): d[(f[1], f[3])] = f[12]
    return d
for s, fns in (("oos", ["diff-oos.tsv"]), ("ho", ["diff-ho.tsv", "diff-ho-v3.tsv", "diff-ho-v31.tsv"])):
    mine = load(os.path.join(H, "probes-dw/logs/lite-%s.tsv" % s))
    for fn in fns:
        t = load(os.path.join(H, "probes-r6fix/logs", fn))
        common = [k for k in mine if k in t]
        same = sum(1 for k in common if mine[k] == t[k])
        print("%s vs probes-r6fix/logs/%s: rows %d, in both %d, same frame bytes %d" % (s, fn, len(mine), len(common), same))
