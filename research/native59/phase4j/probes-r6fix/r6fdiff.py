#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R6FIX): new file, test only; after probes-g2/g2diff.py (lane G2), which is not changed.
# Lite (policy 8) on the 32-64 MiB inputs of a set (inputs3.py: tune, held, oos, ho): NEW must write p4j-sf's frame
# (decision "keep") or p4j-r5's ("split"), or both when they agree ("both"); the frame must not depend on the thread
# count; every NEW frame decodes exactly with NEW at each thread count of THREADS; a NEW frame that differs from
# p4j-r6's also decodes exactly with NEW at 1, 2, 4, 8 and 16 threads and with p4j-sf, p4j-r4g and p4j-rf (one thread).
# MODE=full: sf, r5, rf, r6 and NEW encode and decode under /usr/bin/time -l at every thread count of THREADS
#   (instructions, max RSS); MODE=light (default): sf, r5, r6 encode at one thread only (for the decisions), NEW at
#   every count, with NEW's metrics only.
# Row: set name n threads new rf r6 vs_r6 bytes_sf bytes_r5 bytes_rf bytes_r6 bytes_new dec thr old [metrics]
#   new/rf/r6: the decision seen in each frame (keep / split / both / OTHER; rf "-" in light mode);
#   metrics: per arm (sf r5 rf r6 new; -1 where not measured): encode instructions, decode instructions, encoder max
#   RSS, decoder max RSS.
#   python3 -I r6fdiff.py NEW SET OUT       THREADS ("1 4"), MODE, JOBS (2), TMP
import os, sys, subprocess, filecmp, time, re, shutil
from concurrent.futures import ThreadPoolExecutor
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import inputs3
NEW, SET, OUT = sys.argv[1], sys.argv[2], sys.argv[3]
BIN = inputs3.V + "native-perf-20261217/bench/bin/"
SF, R5, RF, R6, R4G = (BIN + "p4j-" + s for s in ("sf", "r5", "rf", "r6", "r4g"))
QW = inputs3.V + "evidence/quiet-window.log"
TMP = os.environ.get("TMP", inputs3.SCR + "r6fix/diff")
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
FULL = os.environ.get("MODE", "light") == "full"
DECT = [1, 2, 4, 8, 16]
M = 1 << 20
done = set()
if os.path.exists(OUT):
    done = {tuple(l.split("\t")[:2]) for l in open(OUT) if l.strip()}

def quiet():
    while True:
        if " end " in open(QW).read().rstrip("\n").split("\n")[-1]: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

TL = re.compile(r"^\s*(\d+)\s+(.*)$")
def run(b, op, i, o, t, timed=False):
    env = dict(os.environ, KW_POLICY="8", KW_THREADS=str(t))
    if not timed:
        return subprocess.run(["nice", "-n", "10", b, op, i, o], env=env, capture_output=True).returncode, -1, -1
    r = subprocess.run(["nice", "-n", "10", "/usr/bin/time", "-l", b, op, i, o], env=env, capture_output=True, text=True)
    vals = {}
    for line in r.stderr.split("\n"):
        m = TL.match(line)
        if m: vals[m.group(2).strip()] = int(m.group(1))
    return r.returncode, vals.get("instructions retired", -1), vals.get("maximum resident set size", -1)

def eq(a, b): return os.path.exists(a) and os.path.exists(b) and filecmp.cmp(a, b, shallow=False)
def sz(f): return os.path.getsize(f) if os.path.exists(f) else -1
def decision(fx, fs, fr):
    if eq(fx, fs) and eq(fs, fr): return "both"
    if eq(fx, fs): return "keep"
    if eq(fx, fr): return "split"
    return "OTHER"

def one(nm):
    if (SET, nm) in done: return []
    quiet()
    d = os.path.join(TMP, SET + "_" + nm.replace(":", "_").replace("/", "_")); os.makedirs(d, exist_ok=True)
    inp, _ = inputs3.make(SET, nm, d)
    n = os.path.getsize(inp)
    if not (32 * M < n <= 64 * M):
        shutil.rmtree(d, ignore_errors=True); return ["%s\t%s\t%d\toutside" % (SET, nm, n)]
    fs, fr, ff, f6, fn, o, first = (os.path.join(d, s) for s in ("sf", "r5", "rf", "r6", "new", "o", "first"))
    rows = []
    rc = 0
    for t in THR:
        arms = ((SF, fs), (R5, fr), (RF, ff), (R6, f6)) if FULL else (((SF, fs), (R5, fr), (R6, f6)) if t == THR[0] else ())
        met = {f: [-1, -1, -1, -1] for f in (fs, fr, ff, f6, fn)}
        for b, f in arms:
            r, ei, er = run(b, "c", inp, f, t, FULL); rc |= r; met[f][0], met[f][2] = ei, er
            if FULL:
                r, di, dr = run(b, "d", f, o, t, True)
                if r != 0 or not eq(o, inp): rc |= 1
                met[f][1], met[f][3] = di, dr
        r, ei, er = run(NEW, "c", inp, fn, t, True); rc |= r; met[fn][0], met[fn][2] = ei, er
        r, di, dr = run(NEW, "d", fn, o, t, True)
        ok = r == 0 and eq(o, inp); met[fn][1], met[fn][3] = di, dr
        vs6 = "same" if eq(f6, fn) else "DIFF"
        dn, d6 = decision(fn, fs, fr), decision(f6, fs, fr)
        dfr = decision(ff, fs, fr) if FULL else "-"
        if t == THR[0]:
            shutil.copyfile(fn, first); thr = "ok"
        else:
            thr = "ok" if eq(first, fn) else "FAIL-thread-dependent"
        old = "-"
        if vs6 == "DIFF" and t == THR[0]:
            for dt in DECT:
                if dt != t: ok = ok and run(NEW, "d", fn, o, dt)[0] == 0 and eq(o, inp)
            rr = ["ok" if run(b, "d", fn, o, 1)[0] == 0 and eq(o, inp) else "FAIL" for b in (SF, R4G, RF)]
            old = "sf=%s,r4g=%s,rf=%s" % tuple(rr)
        row = [SET, nm, str(n), str(t), dn, dfr, d6, vs6] + [str(sz(f)) for f in (fs, fr, ff, f6, fn)] + \
              ["ok" if ok and rc == 0 else "FAIL", thr, old] + [str(v) for f in (fs, fr, ff, f6, fn) for v in met[f]]
        rows.append("\t".join(row))
        if FULL:
            for f in (fs, fr, ff, f6):
                if os.path.exists(f): os.remove(f)
    shutil.rmtree(d, ignore_errors=True)
    return rows

with open(OUT, "a") as out, ThreadPoolExecutor(int(os.environ.get("JOBS", "2"))) as ex:
    for rows in ex.map(one, inputs3.names(SET)):
        for r in rows:
            out.write(r + "\n")
            f = r.split("\t")
            if len(f) > 8 and (f[13] != "ok" or f[14] != "ok" or "FAIL" in f[15] or f[4] == "OTHER"):
                print("FAIL", r, file=sys.stderr, flush=True)
        out.flush()
print("R6FDIFF DONE", SET, file=sys.stderr)
