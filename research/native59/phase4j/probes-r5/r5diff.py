#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code. The integration's differential proof (ROUND5.md section 5,
# step 5): lane T's whole differential set (probes-t/tdiff.py's inputs) run on the INTEGRATED build. Derived from
# tdiff.py (lane T): same input specs and generators, but every case is encoded by THREE binaries:
#   SF  = bench/bin/p4j-sf (the round's base),  T = bench/bin/p4j-t (lane T's own branch),  NEW (the integrated build)
# and the row says:
#   vs_sf: NEW's frame equals p4j-sf's ("same") or not ("DIFF"); required "same" for every policy but 8 (lite), and
#          for lite outside 32-64 MiB;
#   vs_t:  NEW's frame equals p4j-t's byte for byte; required "same" in EVERY case (lanes V, W and U change no byte,
#          so any difference from lane T's frame would be a merge error);
#   dec:   NEW decodes its own frame exactly at the same thread count;
#   thr:   NEW's frame at every thread count equals its frame at the first count of THREADS;
#   old:   for a frame that differs from p4j-sf's: the unmodified p4j-sf and p4j-r4g decode it exactly (one thread).
# No timing columns (lane T measured them; ROUND5.md: the quiet bench session is a separate step).
#   python3 -I r5diff.py NEW OUT.tsv SPEC...      (SPEC as tdiff.py: panel, diffgen:A-B, vgen, r4fv, four16, wa, FILE)
# Environment: POLICIES (default "7 8 9 10 11 12"), THREADS (default "1 4"), JOBS (default 3), TMP (scratch).
# Before each input the quiet-window log must end in " end " (else wait, re-check every 3 minutes).
import os, sys, subprocess, filecmp, time
from concurrent.futures import ThreadPoolExecutor
NEW, OUT = sys.argv[1], sys.argv[2]
SPECS = sys.argv[3:]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
SF, TB, R4G = BIN + "p4j-sf", BIN + "p4j-t", BIN + "p4j-r4g"
QW = V + "evidence/quiet-window.log"
HERE = os.path.dirname(os.path.abspath(__file__))
H = os.path.dirname(HERE)
TMP = os.environ.get("TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/r5/diff")
POL = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
JOBS = int(os.environ.get("JOBS", "3"))
os.makedirs(TMP, exist_ok=True)
M = 1 << 20

def quiet():
    while True:
        last = open(QW).read().rstrip("\n").split("\n")[-1]
        if " end " in last: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def gitfile(branch, path, out):
    if not os.path.exists(out):
        data = subprocess.run(["git", "-C", H, "show", branch + ":" + path], capture_output=True, check=True).stdout
        open(out, "wb").write(data)
    return out

def cases():  # tdiff.py's
    for s in SPECS:
        if s == "panel":
            for line in open(V + "levels-speed-20261216/files.tsv"):
                f = line.rstrip("\n").split("\t")
                if len(f) >= 4: yield ("panel:" + os.path.basename(f[3]), ("file", f[3]))
        elif s.startswith("diffgen:"):
            a, b = map(int, s[8:].split("-"))
            for i in range(a, b): yield ("diffgen:%d" % i, ("diffgen", str(i)))
        elif s == "vgen":
            g = gitfile("claude/p4j-r4g-verify", "research/native59/phase4j/verify-r4g/vgen.py", TMP + "/vgen.py")
            for l in subprocess.run([sys.executable, "-I", g, "list"], capture_output=True, text=True, check=True).stdout.split("\n"):
                if l.strip(): yield ("vgen:" + l.split()[0], ("vgen", l.split()[0]))
        elif s == "r4fv":
            for k, n in (("hex", 33 * M), ("hex", 48 * M), ("fqfa", 34 * M), ("fqfa", 40 * M), ("csvjson", 34 * M), ("csvjson", 48 * M)):
                yield ("r4fv:%s_%dM" % (k, n // M), ("r4fv", k, str(n)))
        elif s in ("four16", "wa"):
            yield (s, ("mk64", "four16" if s == "four16" else "wa-67108864"))
        else:
            yield ("file:" + os.path.basename(s), ("file", s))

def make(how, d):  # tdiff.py's
    if how[0] == "file": return how[1], False
    inp = os.path.join(d, "in")
    if how[0] == "diffgen":
        subprocess.run([sys.executable, "-I", os.path.join(H, "probes-r4f/diffgen.py"), how[1], inp], check=True, capture_output=True)
    elif how[0] == "vgen":
        subprocess.run([sys.executable, "-I", TMP + "/vgen.py", how[1], inp], check=True)
    elif how[0] == "r4fv":
        g = gitfile("claude/p4j-r4f-verify", "research/native59/phase4j/verify-r4f/gen.py", TMP + "/r4fgen.py")
        subprocess.run([sys.executable, "-I", g, how[1], how[2], inp], check=True)
    elif how[0] == "mk64":
        subprocess.run([sys.executable, "-I", os.path.join(H, "probes-p/mk64.py"), how[1], inp], check=True)
    return inp, True

def run(b, op, i, o, p, t):
    return subprocess.run(["nice", "-n", "10", b, op, i, o], env=dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t)),
                          capture_output=True).returncode

def eq(a, b): return os.path.exists(a) and os.path.exists(b) and filecmp.cmp(a, b, shallow=False)

def one(c):
    name, how = c
    quiet()
    d = os.path.join(TMP, name.replace("/", "_").replace(":", "_")); os.makedirs(d, exist_ok=True)
    inp, gen = make(how, d)
    n = os.path.getsize(inp)
    rows = []
    for p in POL:
        first = os.path.join(d, "new_first")
        for t in THR:
            fs, ft, fn, o = (os.path.join(d, s) for s in ("sf", "t", "new", "o"))
            rc = run(SF, "c", inp, fs, p, t) | run(TB, "c", inp, ft, p, t) | run(NEW, "c", inp, fn, p, t)
            vs_sf = "same" if rc == 0 and eq(fs, fn) else "DIFF"
            vs_t = "same" if rc == 0 and eq(ft, fn) else "DIFF"
            ok = run(NEW, "d", fn, o, p, t) == 0 and eq(o, inp)
            zs, zn = (os.path.getsize(f) if os.path.exists(f) else -1 for f in (fs, fn))
            if t == THR[0]: os.replace(fn, first); fn = first; thr = "ok"
            else: thr = "ok" if eq(first, fn) else "FAIL-thread-dependent"
            old = "-"
            if vs_sf == "DIFF":
                r = []
                for b in (SF, R4G):
                    r.append("ok" if run(b, "d", fn, o, p, 1) == 0 and eq(o, inp) else "FAIL")
                old = "sf=%s,r4g=%s" % tuple(r)
            rows.append("%s\t%d\t%d\t%d\t%s\t%s\t%d\t%d\t%s\t%s\t%s" % (name, n, p, t, vs_sf, vs_t, zs, zn,
                        "ok" if ok else "FAIL", thr, old))
            for f in (fs, ft, os.path.join(d, "new"), o):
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
        bad = [r for r in rows if "\tFAIL" in r or "FAIL" in r.split("\t")[-1] or r.split("\t")[5] != "same"
               or (r.split("\t")[4] != "same" and int(r.split("\t")[2]) != 8)]
        if bad: print("FAIL", bad, file=sys.stderr, flush=True)
print("R5DIFF DONE %d inputs" % done, file=sys.stderr)
