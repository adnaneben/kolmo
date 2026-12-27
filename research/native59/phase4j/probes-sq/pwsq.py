#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): copied from claude/p4j-r9-measure 4047be5d probes-r9m/pw.py; only this header and the arm
# list (CODECS) changed. SQ's slot 1 (ROUND10.md lane SQ): p4j-r9 lite/mix/fast, the 1 MiB oracle p4j-sq-o1m, the K4
# oracle p4j-sq-o1mK4 (K in {1,2,3,4,8}), the 2 MiB oracle p4j-sq-o2m (fast, mix), c18 and the A/A arm p4j-r9-aa-fast
# (bench/bin/p4j-r9-aa, a byte copy of p4j-r9). Each oracle encodes and decodes with its own build. History follows.
# CLAUDE 2026-12-27 (measure R9): copied from probes-r8m (measure R8) with names r8 -> r9, r7c -> r8, r7 -> r9-b0 (the base
# 8e55f739 rebuilt on 2026-12-27) by one perl substitution; older comments keep their history with names mapped the same way.
# CLAUDE 2026-12-26 (measure R8): copied from probes-r7m with arm names r7 -> r8, r6fix -> r8, rf -> r7 (sed); nothing else
# changed. History follows.
# CLAUDE 2026-12-25 (measure R7): copied from probes-r6m (measure R6); new file, not Codex code. Peaks and wall times of
# ROUND7.md section 5 step 8. Changes: the arms are p4j-r9, the round's base p4j-r8 and the older base p4j-r9-b0
# (lite, mix, fast each); the A/A arm runs bench/bin/p4j-r9-aa (a byte copy of p4j-r9) at policy 9.
# For every panel file (bench/panel-quick.tsv + panel-rest.tsv) and every codec below, at THREADS (1 or 4):
# encode three times, then decode three times (each codec decodes the frame it wrote), the codecs alternated per run
# (forward order, then reversed, then forward), each run under /usr/bin/time -l without a shell (the tool itself is
# the measured process). Recorded per (file, codec): input and output bytes, the three wall times, their median,
# user+sys of the median run, and the MAXIMUM of the three runs of ru_maxrss ("maximum resident set size", the
# official memory column) and of peak footprint. The round trip is checked with cmp. Development rows, not timing.
#   pw.py THREADS ROWS.tsv TMPDIR        (resumes: (file, codec) pairs already in ROWS are skipped)
# bsc (Homebrew 3.4.0) is run with the same command at every thread count: it is single-threaded here (its
# user+sys equals its wall; TIMING-p4j-f.md l.5). bzip3 gets -j THREADS. c18 and phase4j get KW_THREADS=THREADS.
import os, subprocess, sys, statistics

BIN = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin"
PANEL = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/panel-%s.tsv"
T = sys.argv[1]; ROWS = sys.argv[2]; TMP = sys.argv[3]
os.makedirs(TMP, exist_ok=True)

def kw(b, pol=None):
    env = {"KW_THREADS": T}
    if pol: env["KW_POLICY"] = pol
    return (env, lambda i, o: [f"{BIN}/{b}", "c", i, o], lambda i, o: [f"{BIN}/{b}", "d", i, o], None)

# (name, env, enc argv, dec argv, stdout mode): stdout mode "o" = the tool writes the output to stdout
CODECS = [
    ("p4j-r9-lite", *kw("p4j-r9", "8")), ("p4j-r9-mix", *kw("p4j-r9", "9")), ("p4j-r9-fast", *kw("p4j-r9", "10")),
    ("p4j-sq-o1m-lite", *kw("p4j-sq-o1m", "8")), ("p4j-sq-o1m-mix", *kw("p4j-sq-o1m", "9")), ("p4j-sq-o1m-fast", *kw("p4j-sq-o1m", "10")),
    ("p4j-sq-o1mK4-lite", *kw("p4j-sq-o1mK4", "8")), ("p4j-sq-o1mK4-mix", *kw("p4j-sq-o1mK4", "9")), ("p4j-sq-o1mK4-fast", *kw("p4j-sq-o1mK4", "10")),
    ("p4j-sq-o2m-mix", *kw("p4j-sq-o2m", "9")), ("p4j-sq-o2m-fast", *kw("p4j-sq-o2m", "10")),
    ("c18", *kw("c18")),
    ("p4j-r9-aa-fast", *kw("p4j-r9-aa", "10")),     # A/A arm: the wall-time noise floor of this run (byte copy of p4j-r9)
]
# CLAUDE 2026-12-25 (measure R6): optional confirmation session for a close count (F2 at 4T was +0.71%, under the 2%
# rule that asks both orders): PW_ONLY=a,b,c keeps only those codecs, in that order; PW_REVERSE=1 reverses the order, so
# the three runs go reversed, forward, reversed. Without these variables the script behaves exactly as probes-r5m's.
if os.environ.get("PW_ONLY"):
    keep = os.environ["PW_ONLY"].split(",")
    CODECS = [c for k in keep for c in CODECS if c[0] == k]
if os.environ.get("PW_REVERSE") == "1":
    CODECS = CODECS[::-1]
COLS = ("file codec threads in out e1 e2 e3 e_med e_cpu e_rss e_fp d1 d2 d3 d_med d_cpu d_rss d_fp").split()

def timed(argv, env, out, mode):
    e = dict(os.environ); e.pop("KW_POLICY", None); e.pop("KW_THREADS", None); e.update(env)
    if os.path.exists(out): os.unlink(out)          # every tool writes a fresh output file
    so = open(out, "wb") if mode == "o" else subprocess.DEVNULL
    r = subprocess.run(["/usr/bin/time", "-l"] + argv, env=e, stdout=so, stderr=subprocess.PIPE)
    if mode == "o": so.close()
    err = r.stderr.decode("utf-8", "replace")
    if r.returncode: raise SystemExit(f"FAILED rc={r.returncode}: {argv}\n{err}")
    v = {}
    for line in err.splitlines():
        p = line.split()
        if len(p) >= 2 and p[0].isdigit(): v[" ".join(p[1:])] = int(p[0])
        if "real" in p and "user" in p:
            v["real"] = float(p[0]); v["cpu"] = float(p[p.index("user") - 1]) + float(p[p.index("sys") - 1])
    return v["real"], v["cpu"], v["maximum resident set size"], v["peak memory footprint"]

def main():
    done = set()
    if os.path.exists(ROWS):
        for l in list(open(ROWS))[1:]:
            c = l.split("\t"); done.add((c[0], c[1]))
    else:
        open(ROWS, "w").write("\t".join(COLS) + "\n")
    files = []
    panels = [sys.argv[4]] if len(sys.argv) > 4 else [PANEL % p for p in ("quick", "rest")]   # 4th arg: a test panel
    for p in panels:
        files += [l.rstrip("\n").split("\t")[3] for l in open(p) if l.strip() and not l.startswith("#")]
    for path in files:
        todo = [c for c in CODECS if (path, c[0]) not in done]
        if not todo: continue
        frame = {c[0]: f"{TMP}/{i}.z" for i, c in enumerate(todo)}
        res = {c[0]: {"c": [], "d": []} for c in todo}
        for op in ("c", "d"):
            for r in range(3):
                for name, env, enc, dec, mode in (todo if r % 2 == 0 else todo[::-1]):
                    if op == "c":
                        res[name]["c"].append(timed(enc(path, frame[name]), env, frame[name], mode))
                    else:
                        out = f"{TMP}/x"
                        res[name]["d"].append(timed(dec(frame[name], out), env, out, mode))
                        if subprocess.run(["cmp", "-s", out, path]).returncode:
                            raise SystemExit(f"ROUND TRIP WRONG {name} T={T} {path}")
                        os.unlink(out)
        with open(ROWS, "a") as f:
            for name, *_ in todo:
                row = [path, name, T, os.path.getsize(path), os.path.getsize(frame[name])]
                for op in ("c", "d"):
                    rs = res[name][op]
                    med = sorted(rs, key=lambda x: x[0])[1]
                    row += [f"{x[0]:.3f}" for x in rs] + [f"{med[0]:.3f}", f"{med[1]:.3f}",
                            max(x[2] for x in rs), max(x[3] for x in rs)]
                f.write("\t".join(str(x) for x in row) + "\n")
        for fr in frame.values():
            if os.path.exists(fr): os.unlink(fr)
        print(f"T={T} {os.path.basename(path)[:40]} done", flush=True)

main()
