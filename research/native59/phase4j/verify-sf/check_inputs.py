# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-23 (lane SF): test only. The checkers' inputs of lane S (verify-s/sgen.py, both lists: lane S's
# equivalence check 3; verify-s-review/gen_s.py kinds and the placed dickens inputs: lane S's adversarial review),
# plus lane SF's own (gen_sf.py, written by fallback_inputs.sh into $T). For each input and policy: p4j-s's and
# p4j-sf's frames (KW_THREADS=4) must be byte-identical, and p4j-sf must decode its frame exactly at KW_THREADS 1, 2,
# 3 and 4. Policies 8-10 for every input; 7-12 for the inputs check 3 ran with all six.
#   python3 -I check_inputs.py JOBS > LOG        (env: SF_BIN = the p4j-sf binary, default bench/bin/p4j-sf)
# Before each input the quiet-window log must end in " end " (else wait, re-check every 3 minutes).
import os, sys, subprocess, filecmp, time, glob
from concurrent.futures import ThreadPoolExecutor
BIN = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/"
SF = os.environ.get("SF_BIN", BIN + "p4j-sf")
QW = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log"
DEV = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/impact/corpus/dev/"
TMP = os.environ.get("TMPD", "/private/tmp/claude-501/s/022577916842/scratchpad/sf/ci")
OWN = os.environ.get("T", "/private/tmp/claude-501/s/022577916842/scratchpad/sf/in2")
HERE = os.path.dirname(os.path.abspath(__file__))
VS, VR = os.path.join(HERE, "..", "verify-s"), os.path.join(HERE, "..", "verify-s-review")
ALL6 = {"tx_2M", "tx_16M", "tx_32M+1", "tx_80M", "odd_mid_2M", "p128_17M", "sorted_8M", "prim_last_2M", "copy_12M",
        "real_24M", "wide_20M", "wide_32M", "wide_24M_k8", "tx_64M+1", "p128_16M", "p256_17M+4096"}
os.makedirs(TMP, exist_ok=True)

def quiet():
    while " end " not in open(QW).read().rstrip("\n").split("\n")[-1]:
        print("waiting for quiet window", file=sys.stderr, flush=True); time.sleep(180)

def run(b, mode, t, i, o, p=None):
    env = dict(os.environ, KW_THREADS=str(t))
    if p is not None: env["KW_POLICY"] = str(p)
    return subprocess.run([b, mode, i, o], env=env, capture_output=True).returncode

cases = []   # (name, generator command or None for an existing file, path)
for lst in ("list", "list2"):
    for l in subprocess.run([sys.executable, "-I", os.path.join(VS, "sgen.py"), lst], capture_output=True, text=True,
                            check=True).stdout.splitlines():
        name = l.split()[0]
        cases.append((name, [sys.executable, "-I", os.path.join(VS, "sgen.py"), name], None))
for kind, n in (("runs2", 3000000), ("runs2", 9000000), ("zeros2", 3000000), ("zeros2r", 3000000), ("ff2", 3145735),
                ("sparse", 4000000), ("text", 3000000)):
    cases.append((f"{kind}_{n}", [sys.executable, "-I", os.path.join(VR, "gen_s.py"), kind, str(n)], None))
for G in (100000, 200000, 300000, 400000):
    for sd in (0, 1):
        cases.append((f"placed{G}.{sd}", [sys.executable, "-I", os.path.join(VR, "gen_s.py"), "placed", str(G)], (sd,)))
for f in sorted(glob.glob(os.path.join(OWN, "*"))):
    if os.path.isfile(f) and not f.endswith(".log"): cases.append(("own:" + os.path.basename(f), None, f))

def one(c):
    name, gen, extra = c
    quiet()
    d = os.path.join(TMP, name.replace(":", "_")); os.makedirs(d, exist_ok=True)
    if gen is None: inp = extra
    else:
        inp = os.path.join(d, "in")
        if not os.path.exists(inp):
            if extra: subprocess.run(gen + [inp, str(extra[0]), DEV + "text__dickens"], check=True)
            else: subprocess.run(gen + [inp], check=True)
    rows = []
    for p in (range(7, 13) if name in ALL6 else (8, 9, 10)):
        a, b, o = (os.path.join(d, s) for s in ("s", "sf", "o"))
        rc = run(BIN + "p4j-s", "c", 4, inp, a, p) | run(SF, "c", 4, inp, b, p)
        same = "SAME" if rc == 0 and filecmp.cmp(a, b, shallow=False) else "DIFF"
        dec = []
        for t in (1, 2, 3, 4):
            r = run(SF, "d", t, b, o)
            dec.append("ok" if r == 0 and filecmp.cmp(o, inp, shallow=False) else "FAIL")
            if os.path.exists(o): os.remove(o)
        rows.append(f"{name}\tn={os.path.getsize(inp)}\tpolicy={p}\tframes {same}\tdecode T1-4 {' '.join(dec)}")
        for x in (a, b):
            if os.path.exists(x): os.remove(x)
    if gen is not None: os.remove(inp)
    return rows

with ThreadPoolExecutor(int(sys.argv[1]) if len(sys.argv) > 1 else 2) as ex:
    for rows in ex.map(one, cases):
        print("\n".join(rows), flush=True)
print("DONE", flush=True)
