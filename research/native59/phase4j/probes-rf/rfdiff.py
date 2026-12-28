#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, not Codex code. Lane RF's differential proof. Derived from probes-r5/r5diff.py
# (same input specs and generators, plus the frames verifier's own inputs and lane RF's "share" inputs). Every case is
# encoded by THREE binaries: SF = bench/bin/p4j-sf, R5 = bench/bin/p4j-r5, NEW (lane RF's build). Row columns:
#   name n policy threads vs_sf vs_r5 bytes_sf bytes_r5 bytes_new dec thr old guard [metrics]
#   vs_sf / vs_r5: NEW's frame equals p4j-sf's / p4j-r5's byte for byte ("same") or not ("DIFF"). Required: both
#          "same" for every policy but 8 (lite), and for lite outside 32-64 MiB.
#   dec:   NEW's frame (made at the first thread count) decodes exactly with NEW at 1, 2, 4, 8 and 16 threads, and
#          the frame made at the other thread count decodes exactly at that count;
#   thr:   NEW's frame at every thread count equals its frame at the first count;
#   old:   for a frame that differs from p4j-sf's: the unmodified p4j-sf and p4j-r4g decode it exactly (one thread);
#   guard: lite, 32-64 MiB only: "keep" (NEW = p4j-sf's frame, not p4j-r5's), "split" (NEW = p4j-r5's, not p4j-sf's),
#          "both" (all three frames equal: lane L splits too), else "OTHER" (an error);
#   metrics (lite, 32-64 MiB only, from /usr/bin/time -l): for sf, r5, new: encode instructions, decode
#          instructions (each decodes its own frame at the same thread count), encoder max RSS, decoder max RSS.
#   python3 -I rfdiff.py NEW OUT.tsv SPEC...   SPEC: panel | diffgen:A-B | vgen | own | new | r4fv | four16 | wa | FILE
# Environment: POLICIES ("7 8 9 10 11 12"), THREADS ("1 4"), JOBS (3), TMP (scratch).
# Before each input the quiet-window log must end in " end " (else wait, re-check every 3 minutes).
import os, sys, subprocess, filecmp, time, re
from concurrent.futures import ThreadPoolExecutor
NEW, OUT = sys.argv[1], sys.argv[2]
SPECS = sys.argv[3:]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
SF, R5, R4G = BIN + "p4j-sf", BIN + "p4j-r5", BIN + "p4j-r4g"
QW = V + "evidence/quiet-window.log"
HERE = os.path.dirname(os.path.abspath(__file__))
H = os.path.dirname(HERE)
SCR = "/private/tmp/claude-501/s/022577916842/scratchpad/rf"
TMP = os.environ.get("TMP", SCR + "/diff")
GEN = SCR + "/gen"   # vgen.py (claude/p4j-r4g-verify), owngen.py (claude/p4j-r5-verify-frames), r4fgen.py (claude/p4j-r4f-verify)
POL = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
DECT = [1, 2, 4, 8, 16]
JOBS = int(os.environ.get("JOBS", "3"))
os.makedirs(TMP, exist_ok=True)
M = 1 << 20

def quiet():
    while True:
        last = open(QW).read().rstrip("\n").split("\n")[-1]
        if " end " in last: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def lst(gen):
    out = subprocess.run([sys.executable, "-I", gen, "list"], capture_output=True, text=True, check=True).stdout
    return [(l.split()[0], int(l.split()[1])) for l in out.split("\n") if l.strip()]

def cases():
    for s in SPECS:
        if s == "panel":
            for line in open(V + "levels-speed-20261216/files.tsv"):
                f = line.rstrip("\n").split("\t")
                if len(f) >= 4: yield ("panel:" + os.path.basename(f[3]), ("file", f[3]))
        elif s.startswith("diffgen:"):
            a, b = map(int, s[8:].split("-"))
            for i in range(a, b): yield ("diffgen:%d" % i, ("diffgen", str(i)))
        elif s in ("vgen", "own", "new"):
            g = {"vgen": GEN + "/vgen.py", "own": GEN + "/owngen.py", "new": HERE + "/newgen.py"}[s]
            for nm, n in lst(g): yield ("%s:%s" % (s, nm), (s, g, nm, n))
        elif s == "r4fv":
            for k, n in (("hex", 33 * M), ("hex", 48 * M), ("fqfa", 34 * M), ("fqfa", 40 * M), ("csvjson", 34 * M), ("csvjson", 48 * M)):
                yield ("r4fv:%s_%dM" % (k, n // M), ("r4fv", k, str(n)))
        elif s in ("four16", "wa"):
            yield (s, ("mk64", "four16" if s == "four16" else "wa-67108864"))
        else:
            yield ("file:" + os.path.basename(s), ("file", s))

def make(how, d):
    if how[0] == "file": return how[1], False
    inp = os.path.join(d, "in")
    if how[0] == "diffgen":
        subprocess.run([sys.executable, "-I", os.path.join(H, "probes-r4f/diffgen.py"), how[1], inp], check=True, capture_output=True)
    elif how[0] in ("vgen", "own", "new"):
        subprocess.run([sys.executable, "-I", how[1], how[2], inp], check=True, capture_output=True)
    elif how[0] == "r4fv":
        subprocess.run([sys.executable, "-I", GEN + "/r4fgen.py", how[1], how[2], inp], check=True, capture_output=True)
    elif how[0] == "mk64":
        subprocess.run([sys.executable, "-I", os.path.join(H, "probes-p/mk64.py"), how[1], inp], check=True, capture_output=True)
    return inp, True

TL = re.compile(r"^\s*(\d+)\s+(.*)$")
def run(b, op, i, o, p, t, timed=False):
    env = dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t))
    if not timed:
        return subprocess.run(["nice", "-n", "10", b, op, i, o], env=env, capture_output=True).returncode, -1, -1
    r = subprocess.run(["/usr/bin/time", "-l", b, op, i, o], env=env, capture_output=True, text=True)
    vals = {}
    for line in r.stderr.split("\n"):
        m = TL.match(line)
        if m: vals[m.group(2).strip()] = int(m.group(1))
    return r.returncode, vals.get("instructions retired", -1), vals.get("maximum resident set size", -1)

def eq(a, b): return os.path.exists(a) and os.path.exists(b) and filecmp.cmp(a, b, shallow=False)
def sz(f): return os.path.getsize(f) if os.path.exists(f) else -1

def one(c):
    name, how = c
    quiet()
    d = os.path.join(TMP, name.replace("/", "_").replace(":", "_")); os.makedirs(d, exist_ok=True)
    inp, gen = make(how, d)
    n = os.path.getsize(inp)
    inr = 32 * M < n <= 64 * M
    rows = []
    for p in POL:
        timed = p == 8 and inr
        first = os.path.join(d, "new_first")
        for t in THR:
            fs, fr, fn, o = (os.path.join(d, s) for s in ("sf", "r5", "new", "o"))
            met = []
            rc = 0
            for b, f in ((SF, fs), (R5, fr), (NEW, fn)):
                r, ei, er = run(b, "c", inp, f, p, t, timed); rc |= r
                met.append([ei, -1, er, -1])
            vs_sf = "same" if rc == 0 and eq(fs, fn) else "DIFF"
            vs_r5 = "same" if rc == 0 and eq(fr, fn) else "DIFF"
            if timed:
                for k, (b, f) in enumerate(((SF, fs), (R5, fr))):
                    r, di, dr = run(b, "d", f, o, p, t, True)
                    if r != 0 or not eq(o, inp): rc |= 1
                    met[k][1], met[k][3] = di, dr
            r, di, dr = run(NEW, "d", fn, o, p, t, timed)
            ok = r == 0 and eq(o, inp)
            met[2][1], met[2][3] = di, dr
            zs, zr, zn = sz(fs), sz(fr), sz(fn)
            if t == THR[0]:
                os.replace(fn, first); fn = first; thr = "ok"
                for dt in DECT:
                    if dt == t: continue
                    ok = ok and run(NEW, "d", fn, o, p, dt)[0] == 0 and eq(o, inp)
            else:
                thr = "ok" if eq(first, fn) else "FAIL-thread-dependent"
            old = "-"
            if vs_sf == "DIFF":
                rr = []
                for b in (SF, R4G):
                    rr.append("ok" if run(b, "d", fn, o, p, 1)[0] == 0 and eq(o, inp) else "FAIL")
                old = "sf=%s,r4g=%s" % tuple(rr)
            guard = "-"
            if timed:
                sr = eq(fs, fr)
                guard = "both" if sr and vs_sf == "same" else ("keep" if vs_sf == "same" and not sr else
                        ("split" if vs_r5 == "same" and not sr else "OTHER"))
            row = [name, str(n), str(p), str(t), vs_sf, vs_r5, str(zs), str(zr), str(zn), "ok" if ok and rc == 0 else "FAIL",
                   thr, old, guard]
            if timed: row += [str(v) for m in met for v in m]
            rows.append("\t".join(row))
            for f in (fs, fr, os.path.join(d, "new"), o):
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
            if f[9] != "ok" or f[10] != "ok" or "FAIL" in f[11] or f[12] == "OTHER" or \
               ((f[4] != "same" or f[5] != "same") and not (f[2] == "8" and inr)):
                bad.append(r)
        if bad: print("FAIL", bad, file=sys.stderr, flush=True)
print("RFDIFF DONE %d inputs" % done, file=sys.stderr)
