#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only, new file. Text layout of a command line: every function's start, end and the
# 16 KiB pages it spans (nm -n), for comparing which image pages a decode touches between two builds.
#   pages.py BIN [FUNC...]     (default: the fast decoders and their callers)
import subprocess, sys
out = subprocess.run(["nm", "-n", sys.argv[1]], capture_output=True, text=True, check=True).stdout.split("\n")
L = []
for l in out:
    p = l.split()
    if len(p) == 3 and p[1] in "tT": L.append((int(p[0], 16), p[2].lstrip("_")))
want = sys.argv[2:] or ["dec_fast", "dec_fast_lp", "dec_fast_lc", "pjm_dec_t", "pjm_dec_links", "dec_task", "decode_task", "run_walk", "b4_inverse", "links"]
for i, (a, n) in enumerate(L):
    if n in want:
        e = L[i + 1][0] if i + 1 < len(L) else a
        print("%-16s %#x-%#x %6d B  pages %#x-%#x" % (n, a, e, e - a, a // 0x4000, (e - 1) // 0x4000))
