#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane T): new file, not Codex code. Lane T's differential proof (ROUND5.md, lane T, proof 1 and 3):
# every input is encoded by REF (bench/bin/p4j-sf) and NEW at each policy and thread count; the frames are compared
# byte for byte; NEW's frame is decoded by NEW (at the same thread count) and, when it differs from REF's, also by the
# unmodified bench/bin/p4j-sf and bench/bin/p4j-r4g (one thread). A changed frame gets one more measured round of REF
# and NEW (/usr/bin/time -l: cycles, instructions, peak footprint, max RSS, encode and decode).
#   python3 -I tdiff.py NEW OUT.tsv SPEC...
# SPEC: panel (the 30 development files), diffgen:A-B (probes-r4f/diffgen.py inputs A..B-1), vgen (R4G-verify's 28
# inputs, verify-r4g/vgen.py from claude/p4j-r4g-verify, extracted to $TMP), r4fv (R4F-verify's six shared-content
# inputs of check 3), four16, wa (webster + akiyo, 80 MiB cut at 64 MiB: wa-67108864), FILE (a path).
# Environment: POLICIES (default "7 8 9 10 11 12"), THREADS (default "1 4"), JOBS (default 2), TMP.
# Before each input the quiet-window log must end in " end " (else wait, re-check every 3 minutes).
import os, sys, subprocess, filecmp, time
from concurrent.futures import ThreadPoolExecutor
NEW, OUT = sys.argv[1], sys.argv[2]
SPECS = sys.argv[3:]
V = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
BIN = V + "native-perf-20261217/bench/bin/"
REF = os.environ.get("REF", BIN + "p4j-sf")
QW = V + "evidence/quiet-window.log"
HERE = os.path.dirname(os.path.abspath(__file__))
H = os.path.dirname(HERE)
TMP = os.environ.get("TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/t/diff")
POL = [int(p) for p in os.environ.get("POLICIES", "7 8 9 10 11 12").split()]
THR = [int(t) for t in os.environ.get("THREADS", "1 4").split()]
JOBS = int(os.environ.get("JOBS", "2"))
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

def cases():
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

def make(how, d):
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

def timed(args, env):
    r = subprocess.run(["/usr/bin/time", "-l"] + args, env=env, capture_output=True, text=True)
    v = {}
    for line in r.stderr.splitlines():
        p = line.split()
        if len(p) >= 2 and p[0].isdigit(): v[" ".join(p[1:])] = int(p[0])
    return r.returncode, (v.get("cycles elapsed", 0), v.get("instructions retired", 0), v.get("peak memory footprint", 0), v.get("maximum resident set size", 0))

def run(b, op, i, o, p, t):
    return timed(["nice", "-n", "10", b, op, i, o], dict(os.environ, KW_POLICY=str(p), KW_THREADS=str(t)))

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
            fr, fn, o = (os.path.join(d, s) for s in ("ref", "new", "o"))
            rc1, er = run(REF, "c", inp, fr, p, t)
            rc2, en = run(NEW, "c", inp, fn, p, t)
            same = rc1 == 0 and rc2 == 0 and filecmp.cmp(fr, fn, shallow=False)
            rc3, dn = run(NEW, "d", fn, o, p, t)
            ok = rc3 == 0 and filecmp.cmp(o, inp, shallow=False)
            # NEW's frame at every thread count must equal NEW's frame at the first thread count of the list
            if t == THR[0]: os.replace(fn, first); fn = first; self1 = True
            else: self1 = rc2 == 0 and filecmp.cmp(first, fn, shallow=False)
            extra = ""
            if not same:
                rc4, dr = run(REF, "d", fr, o, p, t)
                okr = rc4 == 0 and filecmp.cmp(o, inp, shallow=False)
                old = []
                for b in (REF, BIN + "p4j-r4g"):
                    rc5, _ = run(b, "d", fn, o, p, 1)
                    old.append("ok" if rc5 == 0 and filecmp.cmp(o, inp, shallow=False) else "FAIL")
                # one more round of each, for the cycle figures (min of the two)
                _, er2 = run(REF, "c", inp, os.path.join(d, "x"), p, t); _, en2 = run(NEW, "c", inp, os.path.join(d, "x"), p, t)
                _, dr2 = run(REF, "d", fr, o, p, t); _, dn2 = run(NEW, "d", fn, o, p, t)
                mn = lambda a, b: (min(a[0], b[0]), min(a[1], b[1]), max(a[2], b[2]), max(a[3], b[3]))
                er, en, dr, dn = mn(er, er2), mn(en, en2), mn(dr, dr2), mn(dn, dn2)
                extra = "\tref_dec=%s\tsf_dec_new=%s\tr4g_dec_new=%s\tref_e=%s\tnew_e=%s\tref_d=%s\tnew_d=%s" % (
                    "ok" if okr else "FAIL", old[0], old[1], ",".join(map(str, er)), ",".join(map(str, en)),
                    ",".join(map(str, dr)), ",".join(map(str, dn)))
            rows.append("%s\t%d\t%d\t%d\t%s\t%d\t%d\t%s\t%s%s" % (name, n, p, t, "same" if same else "DIFF",
                        os.path.getsize(fr) if os.path.exists(fr) else -1, os.path.getsize(fn) if os.path.exists(fn) else -1,
                        "ok" if ok else "FAIL", "selfT1" if self1 else "FAIL-thread-dependent", extra))
            for f in (fr, os.path.join(d, "new"), o, os.path.join(d, "x")):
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
        bad = [r for r in rows if "\tFAIL" in r or "\tFAIL-" in r]
        if bad: print("FAIL", bad, file=sys.stderr, flush=True)
print("TDIFF DONE %d inputs" % done, file=sys.stderr)
