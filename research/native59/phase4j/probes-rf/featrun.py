#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, a probe driver, not codec code. For every 32-64 MiB input of the lane's
# differential sets: the guard's candidate signals (feat), and the oracle: lite (policy 8) at one thread with
# p4j-sf (one block, or lane L's split) and p4j-r5 (lane T's split): bytes, encode and decode instructions and max
# RSS (/usr/bin/time -l), and the block modes of both frames (probes-r4f/kwparse.py through the bench shell's KWB1).
#   python3 -I featrun.py FEAT OUT.tsv SPEC...   SPEC: panel | diffgen:A-B | vgen | own | r4fv | four16 | wa | new
# Environment: JOBS (3), TMP. Only inputs with 32 MiB < n <= 64 MiB are run (others are skipped).
# Before each input the quiet-window log must end in " end " (else wait, re-check every 3 minutes).
import os, sys, subprocess, time, re
from concurrent.futures import ThreadPoolExecutor
FEAT, OUT = sys.argv[1], sys.argv[2]
SPECS = sys.argv[3:]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
QW = V + "evidence/quiet-window.log"
HERE = os.path.dirname(os.path.abspath(__file__))
H = os.path.dirname(HERE)
SCR = "/private/tmp/claude-501/s/022577916842/scratchpad/rf"
TMP = os.environ.get("TMP", SCR + "/fw")
GEN = SCR + "/gen"
JOBS = int(os.environ.get("JOBS", "3"))
ARMS = os.environ.get("ARMS", "p4j-sf p4j-r5").split()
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
        subprocess.run([sys.executable, "-I", how[1], how[2], inp], check=True)
    elif how[0] == "r4fv":
        subprocess.run([sys.executable, "-I", GEN + "/r4fgen.py", how[1], how[2], inp], check=True)
    elif how[0] == "mk64":
        subprocess.run([sys.executable, "-I", os.path.join(H, "probes-p/mk64.py"), how[1], inp], check=True)
    return inp, True

TL = re.compile(r"^\s*(\d+)\s+(.*)$")
def timed(b, op, i, o, p, t):
    env = dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t))
    r = subprocess.run(["/usr/bin/time", "-l", b, op, i, o], env=env, capture_output=True, text=True)
    vals = {}
    for line in r.stderr.split("\n"):
        m = TL.match(line)
        if m: vals[m.group(2).strip()] = int(m.group(1))
    return r.returncode, vals.get("instructions retired", -1), vals.get("maximum resident set size", -1)

def modes(f):
    r = subprocess.run([sys.executable, "-I", os.path.join(H, "probes-r4f/kwparse.py"), f], capture_output=True, text=True)
    return r.stdout.strip().replace("\t", " ") or "?"

def one(c):
    name, how = c
    if how[0] in ("vgen", "own", "new") and not (32 * M < how[3] <= 64 * M): return None
    quiet()
    d = os.path.join(TMP, name.replace("/", "_").replace(":", "_")); os.makedirs(d, exist_ok=True)
    inp, gen = make(how, d)
    n = os.path.getsize(inp)
    row = None
    if 32 * M < n <= 64 * M:
        ft = subprocess.run([FEAT, inp], capture_output=True, text=True).stdout.strip()
        cols = [name, str(n)]
        for a in ARMS:
            fz, fo = os.path.join(d, a + ".z"), os.path.join(d, a + ".o")
            rc, ei, er = timed(BIN + a, "c", inp, fz, 8, 1)
            rc2, di, dr = timed(BIN + a, "d", fz, fo, 8, 1)
            ok = rc == 0 and rc2 == 0 and subprocess.run(["cmp", "-s", fo, inp]).returncode == 0
            cols += [str(os.path.getsize(fz) if os.path.exists(fz) else -1), str(ei), str(di), str(er), str(dr),
                     "ok" if ok else "FAIL", modes(fz)]
            for f in (fz, fo):
                if os.path.exists(f): os.remove(f)
        cols.append(ft)
        row = "\t".join(cols)
    if gen: os.remove(inp)
    try: os.rmdir(d)
    except OSError: pass
    return row

with open(OUT, "a") as out, ThreadPoolExecutor(JOBS) as ex:
    for row in ex.map(one, list(cases())):
        if row: out.write(row + "\n"); out.flush()
print("FEATRUN DONE", file=sys.stderr)
