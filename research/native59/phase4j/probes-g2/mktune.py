#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, test only. Writes the TUNING inputs of lane G2 (ROUND6.md section 8, item 2:
# lane RF's sets and RF-verify's 38 inputs, every 32-64 MiB input with an oracle row in logs/oracle-tune.tsv) into
# scratch, one file per input, and prints "name<TAB>path" lines (tune.lst). Panel files and RF-verify's degenerate
# inputs are referenced where they are. Generators: probes-r4f/diffgen.py, probes-p/mk64.py, probes-rf/newgen.py
# (in this tree), vgen.py / owngen.py / r4fgen.py (scratch rf/gen, copied there by lane RF from their branches) and
# RF-verify's mygen.py (claude/p4j-rf-verify, copied to scratch by this lane).
#   python3 -I mktune.py ORACLE.tsv > tune.lst      JOBS (4)
import os, sys, subprocess
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); H = os.path.dirname(HERE)
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
SCR = "/private/tmp/claude-501/s/022577916842/scratchpad/"
OUT = SCR + "g2/tune/"
GEN = {"vgen": SCR + "rf/gen/vgen.py", "own": SCR + "rf/gen/owngen.py", "new": HERE + "/../probes-rf/newgen.py",
       "my": SCR + "g2/mygen.py"}
os.makedirs(OUT, exist_ok=True)
names = [l.split("\t")[0] for l in open(sys.argv[1]).read().split("\n")[1:] if l.strip()]
panel = {os.path.basename(l.split("\t")[3].strip()): l.split("\t")[3].strip()
         for l in open(V + "levels-speed-20261216/files.tsv") if l.count("\t") >= 3}

def one(name):
    kind, _, rest = name.partition(":")
    if kind == "panel": return name, panel[rest]
    if kind == "file": return name, SCR + "vrf/degen/" + rest
    f = OUT + name.replace(":", "_")
    if not os.path.exists(f):
        if kind == "diffgen": cmd = [H + "/probes-r4f/diffgen.py", rest, f]
        elif kind in GEN: cmd = [GEN[kind], rest, f]
        elif kind == "r4fv":
            k, m = rest.rsplit("_", 1); cmd = [SCR + "rf/gen/r4fgen.py", k, str(int(m[:-1]) << 20), f]
        elif name == "four16": cmd = [H + "/probes-p/mk64.py", "four16", f]
        elif name == "wa": cmd = [H + "/probes-p/mk64.py", "wa-67108864", f]
        else: raise ValueError(name)
        subprocess.run([sys.executable, "-I"] + cmd, check=True, capture_output=True)
    return name, f

with ThreadPoolExecutor(int(os.environ.get("JOBS", "4"))) as ex:
    for name, f in ex.map(one, names): print("%s\t%s" % (name, f), flush=True)
