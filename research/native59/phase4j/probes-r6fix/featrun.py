#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, test only. Runs a probe binary (feat3, or the guard probe) on every input
# of a set (inputs3.py), one input at a time per job, and appends "set<TAB>name<TAB>probe output" rows to OUT.
# Inputs already in OUT are skipped (resumable). Waits for the quiet-window log to end in " end " before each input.
#   python3 -I featrun.py PROBE SET OUT       JOBS (3), TMP (scratch)
import os, sys, subprocess, time, shutil
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import inputs3
PROBE, SET, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
QW = inputs3.V + "evidence/quiet-window.log"
TMP = os.environ.get("TMP", inputs3.SCR + "r6fix/feat")
done = set()
if os.path.exists(OUT):
    done = {tuple(l.split("\t")[:2]) for l in open(OUT) if l.strip()}

def quiet():
    while True:
        if " end " in open(QW).read().rstrip("\n").split("\n")[-1]: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def one(nm):
    if (SET, nm) in done: return None
    quiet()
    d = os.path.join(TMP, SET + "_" + nm.replace(":", "_").replace("/", "_")); os.makedirs(d, exist_ok=True)
    try:
        f, gen = inputs3.make(SET, nm, d)
        r = subprocess.run(["nice", "-n", "10", PROBE, f], env=dict(os.environ, NAME=nm, SET=SET), capture_output=True, text=True)
        out = r.stdout.strip() if r.returncode == 0 else nm + "\tFAILED rc=%d" % r.returncode
    except Exception as e:
        out = nm + "\tFAILED " + repr(e)[:200]
    shutil.rmtree(d, ignore_errors=True)
    return "%s\t%s" % (SET, out)

with open(OUT, "a") as fo, ThreadPoolExecutor(int(os.environ.get("JOBS", "3"))) as ex:
    for row in ex.map(one, inputs3.names(SET)):
        if row: fo.write(row + "\n"); fo.flush()
print("FEATRUN DONE", SET, file=sys.stderr)
