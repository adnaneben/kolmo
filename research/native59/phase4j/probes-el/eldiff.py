#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane EL): copy of probes-r7/r7diff.py with REF = p4j-r7c (round 8's base), NEW = p4j-el, the
# generators copied to scratch el/gen/ (vgen.py from claude/p4j-r4g-verify verify-r4g/, xgen.py from
# claude/p4j-r6fix-verify verify-r6fix/, unchanged), and POLICIES applied to every set (plan/ROUND8.md 3.0: policies
# 7-12, threads 1 and 4, for every differential set; R7 ran R6FIX's sets and xgen at lite only). Spec hostgen added:
# with r6fix:tune/held/oos/ho and xgen it covers lane GT's guard inputs (probes-gt/gtdiff.py's sets) for the frames.
# CLAUDE 2026-12-25 (lane R7): copy of probes-dr/drdiff.py with NEW = p4j-r7 (the round-7 integration) and the generators
# copied to scratch r7/ (vgen.py from rf/gen, xgen.py from dr/).
# CLAUDE 2026-12-25 (lane DR): new file, test only (lane DA's probes-da/dadiff.py with NEW = p4j-dr). Differential proof of
# plan/ROUND7.md section 3: for every input, policy and thread count, REF (bench/bin/p4j-r6fix) and NEW
# (bench/bin/p4j-dr) encode; the frames must be byte-identical; NEW decodes its frame at the same thread count and the
# result must equal the input. One TSV row per case: name n policy threads same dec bytes.
#   python3 -I drdiff.py OUT.tsv SPEC...
# SPEC: diffgen:A-B (probes-r4f/diffgen.py, policies POLICIES) | vgen (R4G-verify's vgen.py, policies POLICIES) |
#       r6fix:SET (lane R6FIX's sets tune/held/oos/ho through probes-r6fix/inputs3.py; lite only) |
#       xgen (verify:R6FIX's out-of-sample generator verify-r6fix/xgen.py, copied to scratch dr/xgen.py; lite only).
# Waits for the quiet-window log to end in " end " before each input. JOBS (3), TMP, POLICIES (7-12), THREADS (1 4).
import os, sys, subprocess, filecmp, time, shutil
from concurrent.futures import ThreadPoolExecutor
OUT = sys.argv[1]; SPECS = sys.argv[2:]
HERE = os.path.dirname(os.path.abspath(__file__)); H = os.path.dirname(HERE)
sys.path.insert(0, H + "/probes-r6fix")
import inputs3
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
REF, NEW = BIN + os.environ.get("REF", "p4j-r7c"), BIN + os.environ.get("NEW", "p4j-el")
QW = V + "evidence/quiet-window.log"
SCR = "/private/tmp/claude-501/s/022577916842/scratchpad"
VGEN = SCR + "/el/gen/vgen.py"
XGEN = SCR + "/el/gen/xgen.py"
HGEN = SCR + "/el/gen/hostgen.py"  # lane EL: verify:R6FIX's hostgen.py (GT's "host" set)
TMP = os.environ.get("TMP", SCR + "/el/diff")
POL = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
JOBS = int(os.environ.get("JOBS", "3"))
os.makedirs(TMP, exist_ok=True)
done = set()
if os.path.exists(OUT):
    done = {l.split("\t")[0] for l in open(OUT) if l.strip()}

def quiet():
    while True:
        last = open(QW).read().rstrip("\n").split("\n")[-1]
        if " end " in last: return
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def lines(gen):
    out = subprocess.run([sys.executable, "-I", gen, "list"], capture_output=True, text=True, check=True).stdout
    return [l.split()[0] for l in out.split("\n") if l.strip()]

def cases():
    for s in SPECS:
        if s.startswith("diffgen:"):
            a, b = map(int, s[8:].split("-"))
            for i in range(a, b): yield ("diffgen:%d" % i, ("diffgen", str(i)), POL)
        elif s == "vgen":
            for nm in lines(VGEN): yield ("vgen:" + nm, ("vgen", nm), POL)
        elif s.startswith("r6fix:"):
            st = s[6:]
            for nm in inputs3.names(st): yield ("r6fix-%s:%s" % (st, nm), ("r6fix", st, nm), POL)
        elif s == "xgen":
            for nm in lines(XGEN): yield ("xgen:" + nm, ("xgen", nm), POL)
        elif s == "hostgen":
            for nm in lines(HGEN): yield ("hostgen:" + nm, ("hostgen", nm), POL)
        else:
            raise ValueError(s)

def make(how, d):
    inp = os.path.join(d, "in")
    if how[0] == "diffgen":
        subprocess.run([sys.executable, "-I", os.path.join(H, "probes-r4f/diffgen.py"), how[1], inp], check=True, capture_output=True)
    elif how[0] == "vgen":
        subprocess.run([sys.executable, "-I", VGEN, how[1], inp], check=True, capture_output=True)
    elif how[0] == "xgen":
        subprocess.run([sys.executable, "-I", XGEN, how[1], inp], check=True, capture_output=True)
    elif how[0] == "hostgen":
        subprocess.run([sys.executable, "-I", HGEN, how[1], inp], check=True, capture_output=True)
    else:
        f, tmp = inputs3.make(how[1], how[2], d)
        return f, tmp
    return inp, True

def run(b, op, i, o, p, t):
    env = dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t))
    return subprocess.run(["nice", "-n", "10", b, op, i, o], env=env, capture_output=True).returncode

def one(c):
    name, how, pols = c
    if name in done: return []
    quiet()
    d = os.path.join(TMP, name.replace(":", "_").replace("/", "_")); os.makedirs(d, exist_ok=True)
    inp, tmp = make(how, d); n = os.path.getsize(inp)
    rows = []
    fr, fn, o = (os.path.join(d, s) for s in ("ref", "new", "o"))
    for p in pols:
        for t in THR:
            rc = run(REF, "c", inp, fr, p, t) | run(NEW, "c", inp, fn, p, t)
            same = rc == 0 and filecmp.cmp(fr, fn, shallow=False)
            ok = run(NEW, "d", fn, o, p, t) == 0 and filecmp.cmp(o, inp, shallow=False)
            rows.append("\t".join([name, str(n), str(p), str(t), "same" if same else "DIFF", "ok" if ok else "FAIL",
                                   str(os.path.getsize(fn) if os.path.exists(fn) else -1)]))
            for f in (fr, fn, o):
                if os.path.exists(f): os.remove(f)
    if tmp and os.path.exists(inp): os.remove(inp)
    shutil.rmtree(d, ignore_errors=True)
    return rows

allc = list(cases()); bad = 0; k = 0
with open(OUT, "a") as out, ThreadPoolExecutor(JOBS) as ex:
    for rows in ex.map(one, allc):
        for r in rows:
            out.write(r + "\n")
            f = r.split("\t")
            if f[4] != "same" or f[5] != "ok": bad += 1; print("FAIL", r, file=sys.stderr, flush=True)
        out.flush(); k += 1
print("DRDIFF DONE %d inputs, %d failing cases" % (k, bad), file=sys.stderr)
