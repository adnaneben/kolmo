#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane GT): new file, test only; the method of verify:R6FIX's verify-r6fix/pw4.py (claude/p4j-r6fix-verify),
# with lane GT's arms. Encode walls at THREADS (default 4) on the 30 panel files (bench/panel-quick.tsv + panel-rest.tsv):
# for every file every arm encodes three times, the arms alternated per run (ORDER, then reversed, then ORDER); each run
# under /usr/bin/time -l (no shell). Each arm's frame is decoded once by the same binary and compared with the input.
# Recorded per (file, arm): bytes, the three walls and their median, user+sys of the median run, max peak footprint,
# load1 at the file's start. Arms: p4j-r6, p4j-r6fix, p4j-gt at lite; p4j-r6fix and p4j-gt at mix and fast; the A/A
# arm p4j-gt-aa (byte-identical copy of p4j-gt) at lite, last.
#   ORDER=fwd|rev BIN=p4j-gt pw4gt.py ROWS.tsv TMP
import os, sys, subprocess, filecmp, time
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/"
QW = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log"
ROWS, TMP = sys.argv[1], sys.argv[2]; os.makedirs(TMP, exist_ok=True)
TH = os.environ.get("THREADS", "4")
G = os.environ.get("BIN", "p4j-gt")
ARMS = [("p4j-r6-lite", B + "bin/p4j-r6", 8), ("p4j-r6fix-lite", B + "bin/p4j-r6fix", 8), (G + "-lite", B + "bin/" + G, 8),
        ("p4j-r6fix-mix", B + "bin/p4j-r6fix", 9), (G + "-mix", B + "bin/" + G, 9),
        ("p4j-r6fix-fast", B + "bin/p4j-r6fix", 10), (G + "-fast", B + "bin/" + G, 10)]
if os.environ.get("ORDER", "fwd") == "rev": ARMS = ARMS[::-1]
ARMS.append((G + "-aa-lite", B + "bin/" + G + "-aa", 8))
def timed(b, op, i, o, pol):
    env = dict(os.environ, KW_POLICY=str(pol), KW_THREADS=TH)
    if os.path.exists(o): os.unlink(o)
    r = subprocess.run(["/usr/bin/time", "-l", b, op, i, o], env=env, capture_output=True, text=True)
    if r.returncode: raise SystemExit("FAILED %s %s %s" % (b, op, i))
    v = {}
    for line in r.stderr.split("\n"):
        p = line.split()
        if len(p) >= 2 and p[0].isdigit(): v[" ".join(p[1:])] = int(p[0])
        if "real" in p and "user" in p: v["wall"] = float(p[0]); v["cpu"] = float(p[p.index("user") - 1]) + float(p[p.index("sys") - 1])
    return v["wall"], v["cpu"], v["peak memory footprint"]
files = [l.rstrip("\n").split("\t")[3] for f in ("panel-quick.tsv", "panel-rest.tsv") for l in open(B + f) if l.strip() and not l.startswith("#")]
done = set()
if os.path.exists(ROWS): done = {tuple(l.split("\t")[:2]) for l in open(ROWS)}
else: open(ROWS, "w").write("file\tarm\tthreads\tin\tout\te1\te2\te3\te_med\te_cpu\te_fp\tload1\n")
for path in files:
    if all((path, a[0]) in done for a in ARMS): continue
    while " end " not in open(QW).read().rstrip("\n").split("\n")[-1]: time.sleep(180)
    load = os.getloadavg()[0]; E = {a[0]: [] for a in ARMS}
    for k in range(3):
        for nm, b, pol in (ARMS if k != 1 else ARMS[::-1]):
            E[nm].append(timed(b, "c", path, TMP + "/" + nm + ".kw", pol))
    for nm, b, pol in ARMS:
        timed(b, "d", TMP + "/" + nm + ".kw", TMP + "/out", pol)
        if not filecmp.cmp(TMP + "/out", path, shallow=False): raise SystemExit("DECODE WRONG %s %s" % (nm, path))
    with open(ROWS, "a") as fo:
        for nm, b, pol in ARMS:
            e = E[nm]; em = sorted(e)[1]
            fo.write("\t".join(map(str, [path, nm, TH, os.path.getsize(path), os.path.getsize(TMP + "/" + nm + ".kw"),
                     *[x[0] for x in e], em[0], em[1], max(x[2] for x in e), "%.2f" % load])) + "\n")
    for nm, b, pol in ARMS:
        os.unlink(TMP + "/" + nm + ".kw")
    print(os.path.basename(path), "load %.2f" % load, file=sys.stderr, flush=True)
# summary: per arm, the sum of the per-file medians (s); against p4j-r6-lite / p4j-r6fix-*
S = {}
for l in open(ROWS):
    p = l.rstrip("\n").split("\t")
    if p[0] == "file": continue
    S[p[1]] = S.get(p[1], 0.0) + float(p[8])
for a in sorted(S): print("%-22s %.2f" % (a, S[a]))
