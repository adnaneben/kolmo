#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): probes-en/pw_en.py with lane IL's codecs (p4j-r7c against p4j-il, lite, mix and fast,
# and the A/A arm p4j-r7c-aa fast); nothing else changed. New file, not Codex code. Its header:
# CLAUDE 2026-12-25 (lane EN): probes-r6m/pw.py (commit 79f959d7) with lane EN's codecs (p4j-r6fix against p4j-en,
# lite, mix and fast, and an A/A arm); nothing else changed. New file, not Codex code. Original header:
# CLAUDE 2026-12-25 (measure R6): copied from probes-r5m (measure R5) with names r5->r6, sf->rf; new file, not Codex code. Peaks and wall times of ROUND6.md section 5 step 6.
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
    ("p4j-il-lite", *kw("p4j-il", "8")), ("p4j-r7c-lite", *kw("p4j-r7c", "8")),
    ("p4j-il-mix", *kw("p4j-il", "9")), ("p4j-r7c-mix", *kw("p4j-r7c", "9")),
    ("p4j-il-fast", *kw("p4j-il", "10")), ("p4j-r7c-fast", *kw("p4j-r7c", "10")),
    ("p4j-r7c-aa-fast", *kw("p4j-r7c-aa", "10")),  # A/A arm: the wall-time noise floor of this run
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
