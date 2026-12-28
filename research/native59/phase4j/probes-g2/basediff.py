#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): copy of lanes/P0-files/p0diff.py (lane P0) for lane G2's base proof: NEW is the first
# argument; a lite (policy 8) frame of a 32-64 MiB input may differ from p4j-rf's (lane G2's exception) and is then
# marked "g2diff" (it must still decode exactly; probes-g2/g2diff.py checks it fully). Not Codex code.
# For every input and every policy in POLICIES (7-12) and thread count in THREADS (1 4): REF (bench/bin/p4j-rf) and
# NEW encode; the frames must be byte-identical; NEW decodes the frame at the same thread count and
# the result must equal the input. One TSV row per case: name n policy threads same dec bytes.
#   python3 -I basediff.py NEW OUT.tsv SPEC...   SPEC: diffgen:A-B | vgen
# Generators: probes-r4f/diffgen.py (worktree), R4G-verify's vgen.py (lane RF's copy in scratch rf/gen).
# Waits for the quiet-window log to end in " end " before each input. JOBS (3), TMP.
import os, sys, subprocess, filecmp, time
from concurrent.futures import ThreadPoolExecutor
NEW, OUT = sys.argv[1], sys.argv[2]; SPECS = sys.argv[3:]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
REF = BIN + "p4j-rf"
QW = V + "evidence/quiet-window.log"
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = "/private/tmp/claude-501/s/022577916842/scratchpad"
VGEN = SCR + "/rf/gen/vgen.py"
TMP = os.environ.get("TMP", SCR + "/g2/bdiff")
POL = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
JOBS = int(os.environ.get("JOBS", "3"))
os.makedirs(TMP, exist_ok=True)

def quiet():
    while True:
        last = open(QW).read().rstrip("\n").split("\n")[-1]
        if " end " in last: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def cases():
    for s in SPECS:
        if s.startswith("diffgen:"):
            a, b = map(int, s[8:].split("-"))
            for i in range(a, b): yield ("diffgen:%d" % i, ("diffgen", str(i)))
        elif s == "vgen":
            out = subprocess.run([sys.executable, "-I", VGEN, "list"], capture_output=True, text=True, check=True).stdout
            for l in out.split("\n"):
                if l.strip(): yield ("vgen:" + l.split()[0], ("vgen", l.split()[0]))

def make(how, d):
    inp = os.path.join(d, "in")
    if how[0] == "diffgen":
        subprocess.run([sys.executable, "-I", os.path.join(H, "probes-r4f/diffgen.py"), how[1], inp], check=True, capture_output=True)
    else:
        subprocess.run([sys.executable, "-I", VGEN, how[1], inp], check=True, capture_output=True)
    return inp

def run(b, op, i, o, p, t):
    env = dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t))
    return subprocess.run(["nice", "-n", "10", b, op, i, o], env=env, capture_output=True).returncode

def one(c):
    name, how = c
    quiet()
    d = os.path.join(TMP, name.replace(":", "_")); os.makedirs(d, exist_ok=True)
    inp = make(how, d); n = os.path.getsize(inp)
    rows = []
    fr, fn, o = (os.path.join(d, s) for s in ("ref", "new", "o"))
    for p in POL:
        for t in THR:
            rc = run(REF, "c", inp, fr, p, t) | run(NEW, "c", inp, fn, p, t)
            same = rc == 0 and filecmp.cmp(fr, fn, shallow=False)
            ok = run(NEW, "d", fn, o, p, t) == 0 and filecmp.cmp(o, inp, shallow=False)
            lite = p == 8 and 32 * 2**20 < n <= 64 * 2**20
            rows.append("\t".join([name, str(n), str(p), str(t), "same" if same else ("g2diff" if lite else "DIFF"),
                                   "ok" if ok else "FAIL",
                                   str(os.path.getsize(fn) if os.path.exists(fn) else -1)]))
            for f in (fr, fn, o):
                if os.path.exists(f): os.remove(f)
    os.remove(inp)
    try: os.rmdir(d)
    except OSError: pass
    return rows

allc = list(cases()); bad = 0; k = 0
with open(OUT, "a") as out, ThreadPoolExecutor(JOBS) as ex:
    for rows in ex.map(one, allc):
        for r in rows:
            out.write(r + "\n")
            f = r.split("\t")
            if f[4] == "DIFF" or f[5] != "ok": bad += 1; print("FAIL", r, file=sys.stderr, flush=True)
        out.flush(); k += 1
print("BASEDIFF DONE %d inputs, %d failing cases" % (k, bad), file=sys.stderr)
