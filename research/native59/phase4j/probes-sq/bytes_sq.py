#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only (after claude/p4j-dq's probes-dq/bytes30.py; that script
# read only the 30 panel files, this one also reads the generated sets of probes-gt/gtdiff.py). Bytes of each ARM (a
# bench command line from mksq.sh) at each policy, the round trip with the SAME build's decoder (cmp), encode and decode
# instructions retired and max RSS (/usr/bin/time -l), KW_THREADS = THREADS (default 1).
# Inputs: "panel" = the 30 files of levels-speed-20261216/files.tsv; any other SET is one of gtdiff.py's sets (tune held
# oos ho = probes-r6fix/inputs3.py; x host = verify:R6FIX's xgen.py / hostgen.py in scratch), generated per input into
# TMP and deleted after use (all sizes, not only 32-64 MiB). nice 10, at most JOBS (2) at a time. Every job waits while
# an official timing runs (quiet-window.log), while bench/locks/quiet-request exists, or while another lane holds
# bench/locks/final-session.lock.
# Row: set name n arm policy bytes enc_instr dec_instr enc_rss dec_rss rt
#   python3 -I bytes_sq.py OUT.tsv SETS ARM=PATH...    env: POLICIES ("7 8 9 10 11 12"), THREADS (1), JOBS (2), TMP
#   SETS is comma-separated, e.g. panel or tune,held,oos,ho,x,host
import os, sys, subprocess, filecmp, time, re
from concurrent.futures import ThreadPoolExecutor
HERE = os.path.dirname(os.path.abspath(__file__)); H = os.path.dirname(HERE)
sys.path.insert(0, H + "/probes-r6fix")
import inputs3
V = inputs3.V; SCR = inputs3.SCR
QW = V + "evidence/quiet-window.log"
LK = V + "native-perf-20261217/bench/locks/"
OUT = sys.argv[1]; SETS = sys.argv[2].split(",")
ARMS = [a.split("=", 1) for a in sys.argv[3:]]
POL = os.environ.get("POLICIES", "7 8 9 10 11 12").split()
THR = os.environ.get("THREADS", "1")
TMP = os.environ.get("TMP", SCR + "sq/bytes")
XG = {"x": SCR + "gt/gen/xgen.py", "host": SCR + "gt/gen/hostgen.py"}
PANEL = [l.rstrip("\n").split("\t")[3] for l in open(V + "levels-speed-20261216/files.tsv")
         if l.count("\t") >= 3 and l.split("\t")[3].startswith("/")]
done = set()
if os.path.exists(OUT):
    done = {(l.split("\t")[0], l.split("\t")[1], l.split("\t")[3], l.split("\t")[4]) for l in open(OUT) if l.strip()}
TL = re.compile(r"^\s*(\d+)\s+(.*)$")
def quiet():
    while True:
        why = None
        if " end " not in open(QW).read().rstrip("\n").split("\n")[-1]: why = "official timing"
        elif os.path.exists(LK + "quiet-request"): why = "quiet-request"
        elif os.path.isdir(LK + "final-session.lock"):
            try: o = open(LK + "final-session.lock/owner").read()
            except OSError: o = ""
            # CLAUDE 2026-12-27 (lane SQ): SQ's own sessions stop these jobs too (was: other owners only)
            why = "final-session.lock " + o.strip()
        if not why: return
        print("waiting: " + why, file=sys.stderr, flush=True); time.sleep(120)
def names(s):
    if s == "panel": return [os.path.basename(f) for f in PANEL]
    if s in XG:
        out = subprocess.run([sys.executable, "-I", XG[s], "list"], capture_output=True, text=True, check=True).stdout
        return [l.split()[0] for l in out.split("\n") if l.strip()]
    return inputs3.names(s)
def make(s, nm, d):
    if s == "panel": return [f for f in PANEL if os.path.basename(f) == nm][0], False
    if s in XG:
        f = os.path.join(d, "in")
        subprocess.run([sys.executable, "-I", XG[s], nm, f], check=True, capture_output=True)
        return f, True
    return inputs3.make(s, nm, d)
def timed(b, op, i, o, p):
    env = dict(os.environ, KW_POLICY=p, KW_THREADS=THR)
    r = subprocess.run(["nice", "-n", "10", "/usr/bin/time", "-l", b, op, i, o], env=env, capture_output=True, text=True)
    vals = {}
    for line in r.stderr.split("\n"):
        m = TL.match(line)
        if m: vals[m.group(2).strip()] = int(m.group(1))
    return r.returncode, vals.get("instructions retired", -1), vals.get("maximum resident set size", -1)
def one(job):
    s, nm = job
    todo = [(a, b, p) for p in POL for a, b in ARMS if (s, nm, a, p) not in done]
    if not todo: return ""
    quiet()
    d = os.path.join(TMP, "%s_%s" % (s, nm.replace("/", "_").replace(":", "_")))
    os.makedirs(d, exist_ok=True)
    f, rm = make(s, nm, d)
    n = os.path.getsize(f)
    rows = []
    try:
        for a, b, p in todo:
            quiet()
            rc, ei, er = timed(b, "c", f, d + "/z", p)
            rc2, di, dr = timed(b, "d", d + "/z", d + "/o", p)
            ok = rc == 0 and rc2 == 0 and filecmp.cmp(f, d + "/o", shallow=False)
            rows.append("%s\t%s\t%d\t%s\t%s\t%d\t%d\t%d\t%d\t%d\t%s\n" % (s, nm, n, a, p, os.path.getsize(d + "/z") if rc == 0 else -1,
                                                                    ei, di, er, dr, "ok" if ok else "FAIL"))
            for x in ("z", "o"):
                if os.path.exists(d + "/" + x): os.remove(d + "/" + x)
    finally:
        for x in os.listdir(d): os.remove(os.path.join(d, x))
        os.rmdir(d)
    return "".join(rows)
jobs = [(s, nm) for s in SETS for nm in names(s)]
with open(OUT, "a") as fo, ThreadPoolExecutor(int(os.environ.get("JOBS", "2"))) as ex:
    for r in ex.map(one, jobs):
        if r:
            fo.write(r); fo.flush()
            if "FAIL" in r: print("FAIL", r.strip(), file=sys.stderr, flush=True)
print("bytes_sq done", file=sys.stderr)
