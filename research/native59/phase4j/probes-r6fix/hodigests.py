#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, test only. Generates every input of hogen.py (the held-out set) once in
# scratch, prints "name n sha256" per input (sorted by name) and deletes the input: the digests committed BEFORE any
# tuning (hogen.sha256). With CHECK=hogen.sha256 it compares instead (generator determinism).
#   python3 -I hodigests.py > hogen.sha256      JOBS (3), TMP (scratch)
import os, sys, subprocess
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = os.environ.get("TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/r6fix/hodig")
os.makedirs(TMP, exist_ok=True)
names = [l.split()[0] for l in subprocess.run([sys.executable, "-I", HERE + "/hogen.py", "list"], capture_output=True,
                                                text=True, check=True).stdout.split("\n") if l.strip()]
def one(nm):
    f = os.path.join(TMP, nm)
    r = subprocess.run([sys.executable, "-I", HERE + "/hogen.py", nm, f, "x"], capture_output=True, text=True)
    if os.path.exists(f): os.unlink(f)
    if r.returncode: return nm + " FAILED " + r.stderr.strip().split("\n")[-1]
    return r.stdout.strip()
with ThreadPoolExecutor(int(os.environ.get("JOBS", "3"))) as ex: rows = list(ex.map(one, names))
rows.sort()
if os.environ.get("CHECK"):
    old = sorted(l.strip() for l in open(os.environ["CHECK"]) if l.strip())
    print("SAME" if old == rows else "DIFFERENT"); sys.exit(0 if old == rows else 1)
print("\n".join(rows))
