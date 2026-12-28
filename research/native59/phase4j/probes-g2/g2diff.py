#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, not Codex code. Lane G2's differential, after probes-rf/rfdiff.py (lane RF).
# Four encoders: SF = bench/bin/p4j-sf, R5 = p4j-r5, RF = p4j-rf (the base), NEW (lane G2's build).
#   lite (policy 8) on 32-64 MiB: all four encode and decode their own frames under /usr/bin/time -l (instructions,
#     max RSS); NEW must equal SF's frame (guard "keep") or R5's ("split"), or all three (lane L cuts: "both");
#   every other policy, and lite outside 32-64 MiB: RF and NEW only, frames must be identical.
# Every NEW frame decodes exactly with NEW at the same thread count. A NEW frame that differs from RF's (a changed
# frame) also decodes exactly with NEW at 1, 2, 4, 8 and 16 threads and with the unmodified p4j-sf and p4j-r4g (one
# thread). thr: NEW's frame at every thread count equals its frame at the first.
# Row: name n policy threads g2 rf vs_rf bytes_sf bytes_r5 bytes_rf bytes_new dec thr old [metrics]
#   g2 / rf: the decision seen in the frames (keep / split / both / OTHER; "-" outside lite 32-64 MiB);
#   metrics (lite 32-64 MiB): for sf, r5, rf, new: encode instructions, decode instructions, encoder max RSS, decoder
#   max RSS.
#   python3 -I g2diff.py NEW OUT.tsv SPEC...   SPEC: panel | held | list:FILE (name TAB path) | FILE
# Environment: POLICIES ("8"), THREADS ("1 4"), JOBS (2), TMP (scratch). Waits for the quiet-window log to end in
# " end " before each input.
import os, sys, subprocess, filecmp, time, re
from concurrent.futures import ThreadPoolExecutor
NEW, OUT = sys.argv[1], sys.argv[2]
SPECS = sys.argv[3:]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
SF, R5, RF, R4G = BIN + "p4j-sf", BIN + "p4j-r5", BIN + "p4j-rf", BIN + "p4j-r4g"
QW = V + "evidence/quiet-window.log"
HERE = os.path.dirname(os.path.abspath(__file__))
TMP = os.environ.get("TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/g2/diff")
POL = [int(p) for p in os.environ.get("POLICIES", "8").split()]
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
DECT = [1, 2, 4, 8, 16]
JOBS = int(os.environ.get("JOBS", "2"))
os.makedirs(TMP, exist_ok=True)
M = 1 << 20

def quiet():
    while True:
        last = open(QW).read().rstrip("\n").split("\n")[-1]
        if " end " in last: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def cases():
    for s in SPECS:
        if s == "panel":
            for line in open(V + "levels-speed-20261216/files.tsv"):
                f = line.rstrip("\n").split("\t")
                if len(f) >= 4: yield ("panel:" + os.path.basename(f[3]), ("file", f[3]))
        elif s == "held":
            out = subprocess.run([sys.executable, "-I", HERE + "/heldgen.py", "list"], capture_output=True, text=True,
                                 check=True).stdout
            for l in out.split("\n"):
                if l.strip(): yield ("held:" + l.split()[0], ("held", l.split()[0]))
        elif s.startswith("list:"):
            for l in open(s[5:]):
                nm, p = l.rstrip("\n").split("\t"); yield (nm, ("file", p))
        else:
            yield ("file:" + os.path.basename(s), ("file", s))

def make(how, d):
    if how[0] == "file": return how[1], False
    inp = os.path.join(d, "in")
    subprocess.run([sys.executable, "-I", HERE + "/heldgen.py", how[1], inp], check=True, capture_output=True)
    return inp, True

TL = re.compile(r"^\s*(\d+)\s+(.*)$")
def run(b, op, i, o, p, t, timed=False):
    env = dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t))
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
    sr = eq(fs, fr)
    if sr and eq(fx, fs): return "both"
    if eq(fx, fs): return "keep"
    if eq(fx, fr): return "split"
    return "OTHER"

def one(c):
    name, how = c
    quiet()
    d = os.path.join(TMP, name.replace("/", "_").replace(":", "_")); os.makedirs(d, exist_ok=True)
    inp, gen = make(how, d)
    n = os.path.getsize(inp)
    inr = 32 * M < n <= 64 * M
    rows = []
    for p in POL:
        lite = p == 8 and inr
        first = os.path.join(d, "new_first")
        for t in THR:
            fs, fr, ff, fn, o = (os.path.join(d, s) for s in ("sf", "r5", "rf", "new", "o"))
            arms = ((SF, fs), (R5, fr), (RF, ff), (NEW, fn)) if lite else ((RF, ff), (NEW, fn))
            met = {}
            rc = 0
            for b, f in arms:
                r, ei, er = run(b, "c", inp, f, p, t, lite); rc |= r
                met[f] = [ei, -1, er, -1]
            for b, f in arms[:-1]:
                if lite:
                    r, di, dr = run(b, "d", f, o, p, t, True)
                    if r != 0 or not eq(o, inp): rc |= 1
                    met[f][1], met[f][3] = di, dr
            r, di, dr = run(NEW, "d", fn, o, p, t, lite)
            ok = r == 0 and eq(o, inp)
            met[fn][1], met[fn][3] = di, dr
            mets = [met.get(f) for f in (fs, fr, ff, fn)]
            vs_rf = "same" if eq(ff, fn) else "DIFF"
            g2 = decision(fn, fs, fr) if lite else "-"
            gr = decision(ff, fs, fr) if lite else "-"
            if t == THR[0]:
                os.replace(fn, first); fn = first; thr = "ok"
            else:
                thr = "ok" if eq(first, fn) else "FAIL-thread-dependent"
            old = "-"
            if vs_rf == "DIFF":
                for dt in DECT:
                    if dt != t: ok = ok and run(NEW, "d", fn, o, p, dt)[0] == 0 and eq(o, inp)
                rr = ["ok" if run(b, "d", fn, o, p, 1)[0] == 0 and eq(o, inp) else "FAIL" for b in (SF, R4G)]
                old = "sf=%s,r4g=%s" % tuple(rr)
            row = [name, str(n), str(p), str(t), g2, gr, vs_rf, str(sz(fs) if lite else -1), str(sz(fr) if lite else -1),
                   str(sz(ff)), str(sz(fn)), "ok" if ok and rc == 0 else "FAIL", thr, old]
            if lite: row += [str(v) for m in mets for v in m]
            rows.append("\t".join(row))
            for f in (fs, fr, ff, os.path.join(d, "new"), o):
                if os.path.exists(f): os.remove(f)
        if os.path.exists(first): os.remove(first)
    if gen: os.remove(inp)
    try: os.rmdir(d)
    except OSError: pass
    return rows

allc = list(cases())
done = 0
with open(OUT, "a") as out, ThreadPoolExecutor(JOBS) as ex:
    for rows in ex.map(one, allc):
        for r in rows: out.write(r + "\n")
        out.flush(); done += 1
        bad = []
        for r in rows:
            f = r.split("\t")
            inr = 32 * M < int(f[1]) <= 64 * M
            if f[11] != "ok" or f[12] != "ok" or "FAIL" in f[13] or f[4] == "OTHER" or \
               (f[6] != "same" and not (f[2] == "8" and inr)):
                bad.append(r)
        if bad: print("FAIL", bad, file=sys.stderr, flush=True)
print("G2DIFF DONE %d inputs" % done, file=sys.stderr)
