#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane GT): new file, test only. Lane GT's guard check on the guard sets, policy 8 (lite):
#   probe  probes-gt/gtcheck (built from this tree): the block count at threads 1 2 3 4 8 16 equals version 3.2's as
#          lane R6FIX wrote it, and every trial result handed to a block equals that block's own trial;
#   frames NEW encodes at every count in ENC (1 4 16); each frame must be byte-identical to p4j-r6fix@1
#          (bench/bin/p4j-r6fix, the round's base).
# Sets: tune held oos ho (probes-r6fix/inputs3.py: G2's tuning and held-out sets, the R6 frames verifier's OOS set,
# R6FIX's held-out set), x and host (verify:R6FIX's xgen.py and hostgen.py, copied into scratch by git show).
# Inputs outside 32-64 MiB are skipped (the guard is not asked there). Quiet-window gated; inputs deleted after use.
# Row: set name n probe_row... frames(ok|FAIL) enc_ms(new@1) enc_ms(base@1)
#   python3 -I gtdiff.py OUT.tsv SET...    env: NEW, PROBE, ENC, JOBS (2), TMP
import os, sys, subprocess, filecmp, time
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); H = os.path.dirname(HERE)
sys.path.insert(0, H + "/probes-r6fix")
import inputs3
OUT = sys.argv[1]; SETS = sys.argv[2:]
V = inputs3.V; SCR = inputs3.SCR
BASE = V + "native-perf-20261217/bench/bin/p4j-r6fix"
NEW = os.environ["NEW"]; PROBE = os.environ["PROBE"]
ENC = [int(t) for t in os.environ.get("ENC", "1 4 16").split()]
TMP = os.environ.get("TMP", SCR + "gt/diff")
QW = V + "evidence/quiet-window.log"
XG = {"x": SCR + "gt/gen/xgen.py", "host": SCR + "gt/gen/hostgen.py"}
M = 1 << 20
done = set()
if os.path.exists(OUT):
    done = {tuple(l.split("\t")[:2]) for l in open(OUT) if l.strip()}
def quiet():
    while " end " not in open(QW).read().rstrip("\n").split("\n")[-1]:
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)
def names(s):
    if s in XG:
        out = subprocess.run([sys.executable, "-I", XG[s], "list"], capture_output=True, text=True, check=True).stdout
        return [l.split()[0] for l in out.split("\n") if l.strip()]
    return inputs3.names(s)
def make(s, nm, d):
    if s in XG:
        f = os.path.join(d, "in")
        subprocess.run([sys.executable, "-I", XG[s], nm, f], check=True, capture_output=True)
        return f, True
    return inputs3.make(s, nm, d)
def enc(b, i, o, t):
    env = dict(os.environ, KW_POLICY="8", KW_THREADS=str(t))
    s = time.time()
    r = subprocess.run(["nice", "-n", "10", b, "c", i, o], env=env, capture_output=True)
    return r.returncode, (time.time() - s) * 1e3
def one(job):
    s, nm = job
    if (s, nm) in done: return None
    quiet()
    d = os.path.join(TMP, "%s_%s" % (s, nm.replace("/", "_").replace(":", "_")))
    os.makedirs(d, exist_ok=True)
    f, rm = make(s, nm, d)
    n = os.path.getsize(f)
    try:
        if n <= 32 * M or n > 64 * M:
            return "%s\t%s\t%d\toutside\n" % (s, nm, n)
        p = subprocess.run(["nice", "-n", "10", PROBE, f], env=dict(os.environ, NAME=nm, REPS="2"), capture_output=True, text=True)
        prow = p.stdout.strip().split("\t")[2:] if p.stdout.strip() else ["NOPROBE"]
        if p.returncode: prow.append("PROBEFAIL:" + p.stderr.strip().replace("\n", " | "))
        rc, tb = enc(BASE, f, d + "/base", 1)
        ok = rc == 0
        tn = -1
        for t in ENC:
            rc, ms = enc(NEW, f, d + "/new%d" % t, t)
            if t == 1: tn = ms
            ok = ok and rc == 0 and filecmp.cmp(d + "/base", d + "/new%d" % t, shallow=False)
        return "%s\t%s\t%d\t%s\t%s\t%.0f\t%.0f\n" % (s, nm, n, "\t".join(prow), "ok" if ok else "FAIL", tn, tb)
    finally:
        for x in os.listdir(d): os.remove(os.path.join(d, x))
        os.rmdir(d)
jobs = [(s, nm) for s in SETS for nm in names(s)]
with open(OUT, "a") as fo, ThreadPoolExecutor(int(os.environ.get("JOBS", "2"))) as ex:
    for r in ex.map(one, jobs):
        if r:
            fo.write(r); fo.flush()
            if "FAIL" in r: print("FAIL", r.strip(), file=sys.stderr, flush=True)
