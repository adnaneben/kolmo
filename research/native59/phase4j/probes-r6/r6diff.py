#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. The differential proof of the round-6 integration
# (plan/ROUND6.md section 3 "base proofs" and section 8 "Integration" of lane G2), after P0's p0diff.py and lane G2's
# g2diff.py. For every input, every policy in POLICIES (7-12) and thread count in THREADS (1 4):
#   - NEW (bench/bin/p4j-r6) and REF (bench/bin/p4j-rf, the round's base) encode;
#   - lite (policy 8) on inputs of more than 32 MiB and at most 64 MiB (lane G2's exception): NEW must equal lane G2's
#     own binary (bench/bin/p4j-g2) byte for byte; whether it also equals p4j-rf is recorded (same / DIFF);
#   - every other case: NEW must equal p4j-rf byte for byte;
#   - NEW decodes its frame at the same thread count, exactly; the frame at every thread count equals the first one;
#   - a NEW frame that differs from p4j-rf's also decodes exactly with NEW at 1, 2, 4, 8 and 16 threads and with the
#     unmodified p4j-sf and p4j-r4g at one thread.
# Row: name n policy threads vs_rf vs_g2 dec thr old bytes_new bytes_rf
#   vs_g2: same / DIFF for lite 32-64 MiB, "-" elsewhere; old: "-" or "sf=ok,r4g=ok".
#   python3 -I r6diff.py OUT.tsv SPEC...   SPEC: diffgen:A-B | vgen | held | tune
#     tune = lane G2's 186 tuning inputs (names from the scratch tune.lst of lane G2; regenerated one at a time with
#     probes-g2/mktune.py's generators and deleted after use); held = probes-g2/heldgen.py's 74 held-out inputs.
# Environment: POLICIES, THREADS, JOBS (3), TMP, ONLY (comma-separated input names: only these),
# SKIPLIST (a file of input names to leave out). Waits for the quiet-window log to end in " end " before each input.
import os, sys, subprocess, filecmp, time
from concurrent.futures import ThreadPoolExecutor
OUT = sys.argv[1]; SPECS = sys.argv[2:]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
NEW, REF, G2, SF, R4G = (BIN + b for b in ("p4j-r6", "p4j-rf", "p4j-g2", "p4j-sf", "p4j-r4g"))
NEW = os.environ.get("NEWBIN", NEW)
QW = V + "evidence/quiet-window.log"
H = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SCR = "/private/tmp/claude-501/s/022577916842/scratchpad/"
TMP = os.environ.get("TMP", SCR + "r6/diff")
POL = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
JOBS = int(os.environ.get("JOBS", "3"))
M = 1 << 20
GEN = {"vgen": SCR + "rf/gen/vgen.py", "own": SCR + "rf/gen/owngen.py", "new": H + "/probes-rf/newgen.py",
       "my": SCR + "g2/mygen.py"}
os.makedirs(TMP, exist_ok=True)

def quiet():
    while True:
        last = open(QW).read().rstrip("\n").split("\n")[-1]
        if " end " in last: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def cases():
    panel = {os.path.basename(l.split("\t")[3].strip()): l.split("\t")[3].strip()
             for l in open(V + "levels-speed-20261216/files.tsv") if l.count("\t") >= 3}
    for s in SPECS:
        if s.startswith("diffgen:"):
            a, b = map(int, s[8:].split("-"))
            for i in range(a, b): yield ("diffgen:%d" % i, ("gen", [H + "/probes-r4f/diffgen.py", str(i)]))
        elif s == "vgen":
            out = subprocess.run([sys.executable, "-I", GEN["vgen"], "list"], capture_output=True, text=True, check=True).stdout
            for l in out.split("\n"):
                if l.strip(): yield ("vgen:" + l.split()[0], ("gen", [GEN["vgen"], l.split()[0]]))
        elif s == "held":
            out = subprocess.run([sys.executable, "-I", H + "/probes-g2/heldgen.py", "list"], capture_output=True,
                                 text=True, check=True).stdout
            for l in out.split("\n"):
                if l.strip(): yield ("held:" + l.split()[0], ("gen", [H + "/probes-g2/heldgen.py", l.split()[0]]))
        elif s == "tune":   # lane G2's tuning inputs; the generator choice is probes-g2/mktune.py's
            for l in open(SCR + "g2/tune.lst"):
                name = l.split("\t")[0].strip()
                if not name: continue
                kind, _, rest = name.partition(":")
                if kind == "panel": yield ("tune:" + name, ("file", panel[rest]))
                elif kind == "file": yield ("tune:" + name, ("file", SCR + "vrf/degen/" + rest))
                elif kind == "diffgen": yield ("tune:" + name, ("gen", [H + "/probes-r4f/diffgen.py", rest]))
                elif kind in GEN: yield ("tune:" + name, ("gen", [GEN[kind], rest]))
                elif kind == "r4fv":
                    k, m = rest.rsplit("_", 1)
                    yield ("tune:" + name, ("gen", [SCR + "rf/gen/r4fgen.py", k, str(int(m[:-1]) << 20)]))
                elif name == "four16": yield ("tune:" + name, ("gen", [H + "/probes-p/mk64.py", "four16"]))
                elif name == "wa": yield ("tune:" + name, ("gen", [H + "/probes-p/mk64.py", "wa-67108864"]))
                else: raise ValueError(name)
        else: raise ValueError(s)

def make(how, d):
    if how[0] == "file": return how[1], False
    inp = os.path.join(d, "in")
    subprocess.run([sys.executable, "-I"] + how[1] + [inp], check=True, capture_output=True)
    return inp, True

def run(b, op, i, o, p, t):
    env = dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t))
    return subprocess.run(["nice", "-n", "10", b, op, i, o], env=env, capture_output=True).returncode

def eq(a, b): return os.path.exists(a) and os.path.exists(b) and filecmp.cmp(a, b, shallow=False)
def sz(f): return os.path.getsize(f) if os.path.exists(f) else -1

def one(c):
    name, how = c
    quiet()
    d = os.path.join(TMP, name.replace(":", "_").replace("/", "_")); os.makedirs(d, exist_ok=True)
    inp, gen = make(how, d); n = os.path.getsize(inp)
    inr = 32 * M < n <= 64 * M
    rows = []
    fr, fn, fg, o, first = (os.path.join(d, s) for s in ("ref", "new", "g2", "o", "first"))
    for p in POL:
        lite = p == 8 and inr
        for k, t in enumerate(THR):
            rc = run(REF, "c", inp, fr, p, t) | run(NEW, "c", inp, fn, p, t)
            vs_rf = "same" if rc == 0 and eq(fr, fn) else "DIFF"
            vs_g2 = "-"
            if lite:
                rc |= run(G2, "c", inp, fg, p, t)
                vs_g2 = "same" if eq(fg, fn) else "DIFF"
            ok = rc == 0 and run(NEW, "d", fn, o, p, t) == 0 and eq(o, inp)
            if k == 0:   # CLAUDE 2026-12-24 (lane R6): a failed encode leaves no frame: a FAIL row, not a crash
                if os.path.exists(fn): os.replace(fn, first)
                fn2 = first; thr = "ok"
            else: fn2 = fn; thr = "ok" if eq(first, fn) else "FAIL-thread-dependent"
            old = "-"
            if vs_rf == "DIFF":
                for dt in (1, 2, 4, 8, 16):
                    if dt != t: ok = ok and run(NEW, "d", fn2, o, p, dt) == 0 and eq(o, inp)
                rr = ["ok" if run(b, "d", fn2, o, p, 1) == 0 and eq(o, inp) else "FAIL" for b in (SF, R4G)]
                old = "sf=%s,r4g=%s" % tuple(rr)
            rows.append("\t".join([name, str(n), str(p), str(t), vs_rf, vs_g2, "ok" if ok else "FAIL", thr, old,
                                   str(sz(fn2)), str(sz(fr))]))
            for f in (fr, fn, fg, o):
                if os.path.exists(f): os.remove(f)
        if os.path.exists(first): os.remove(first)
    if gen: os.remove(inp)
    try: os.rmdir(d)
    except OSError: pass
    return rows

def bad(r):
    f = r.split("\t")
    lite = f[2] == "8" and 32 * M < int(f[1]) <= 64 * M
    return f[6] != "ok" or f[7] != "ok" or "FAIL" in f[8] or (lite and f[5] != "same") or (not lite and f[4] != "same")

allc = list(cases()); nbad = 0; k = 0
if os.environ.get("ONLY"):   # CLAUDE 2026-12-24 (lane R6): ONLY=name,name... re-runs just these inputs
    allc = [c for c in allc if c[0] in os.environ["ONLY"].split(",")]
if os.environ.get("SKIPLIST"):   # CLAUDE 2026-12-24 (lane R6): a file of input names already proven: skip them
    done = set(l.strip() for l in open(os.environ["SKIPLIST"]))
    allc = [c for c in allc if c[0] not in done]
with open(OUT, "a") as out, ThreadPoolExecutor(JOBS) as ex:
    for rows in ex.map(one, allc):
        for r in rows:
            out.write(r + "\n")
            if bad(r): nbad += 1; print("FAIL", r, file=sys.stderr, flush=True)
        out.flush(); k += 1
print("R6DIFF DONE %d inputs, %d failing cases" % (k, nbad), file=sys.stderr)
