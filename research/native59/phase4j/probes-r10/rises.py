#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): new file, not Codex code. Lists every per-file ru_maxrss rise (min of 3 runs, cells
# >= +16 KiB) of p4j-r10 against the same-session rebuilt base p4j-r10-b0 from probes-r8/pkmin.py's summaries
# (logs/peaks-r10-T{1,4}-{d,c}.min), one markdown bullet per side, for lanes/R10.md (decision 8).
#   python3 -I probes-r10/rises.py LOGDIR
import sys
D = sys.argv[1]
LAB = {"T1-d": "1T decoder", "T1-c": "1T encoder", "T4-d": "4T decoder", "T4-c": "4T encoder"}
for k, v in LAB.items():
    out, on = [], False
    for l in open("%s/peaks-r10-%s.min" % (D, k)).read().split("\n"):
        if l.startswith("p4j-r10 vs p4j-r10-b0") and not on and not out:
            on = True; continue
        if on:
            if l.startswith("p4j-") or l.startswith("=="): break
            if l.strip().startswith("rise"):
                p = l.split(); out.append("%s: %s" % (p[1], " ".join(p[2:])))
    print("- **%s:** %s." % (v, "; ".join(out)))
