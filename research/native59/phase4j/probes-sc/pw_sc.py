#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): copy of probes-r9m/pw.py (branch claude/p4j-r9-measure, measure R9) with lane SC's arms and
# two switches; the measuring code is unchanged. Development rows, not timing.
# Arms: p4j-r9 (the base) and p4j-sc (lane SC) lite/mix/fast, p4j-sc-b0-fast (the base 895f715b rebuilt this session:
# freshly linked image control), c18, and the A/A arm p4j-r9-aa-fast (a byte copy of p4j-r9).
# Switches: PW_RUNS=N runs per direction (default 3; the median is the middle run); PW_REVERSE=1 reverses the arm order
# (the runs then go reversed, forward, reversed, ...); PW_ONLY=a,b,c keeps only those arms, in that order.
# Original description (measure R7/R8/R9): for every panel file (bench/panel-quick.tsv + panel-rest.tsv) and every codec,
# at THREADS: encode N times, then decode N times (each codec decodes the frame it wrote), the codecs alternated per
# run, each run under /usr/bin/time -l without a shell. Recorded per (file, codec): input and output bytes, the wall
# times, their median, user+sys of the median run, and the MAXIMUM over the runs of ru_maxrss and of peak footprint.
# The round trip is checked with cmp.
#   pw_sc.py THREADS ROWS.tsv TMPDIR [PANEL.tsv]     (resumes: (file, codec) pairs already in ROWS are skipped)
import os, subprocess, sys

BIN = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin"
PANEL = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/panel-%s.tsv"
T = sys.argv[1]; ROWS = sys.argv[2]; TMP = sys.argv[3]
RUNS = int(os.environ.get("PW_RUNS", "3"))
os.makedirs(TMP, exist_ok=True)

def kw(b, pol=None):
    env = {"KW_THREADS": T}
    if pol: env["KW_POLICY"] = pol
    return (env, lambda i, o: [f"{BIN}/{b}", "c", i, o], lambda i, o: [f"{BIN}/{b}", "d", i, o], None)

CODECS = [
    ("p4j-r9-lite", *kw("p4j-r9", "8")), ("p4j-r9-mix", *kw("p4j-r9", "9")), ("p4j-r9-fast", *kw("p4j-r9", "10")),
    ("p4j-sc-lite", *kw("p4j-sc", "8")), ("p4j-sc-mix", *kw("p4j-sc", "9")), ("p4j-sc-fast", *kw("p4j-sc", "10")),
    ("p4j-sc-b0-fast", *kw("p4j-sc-b0", "10")),
    ("c18", *kw("c18")),
    ("p4j-r9-aa-fast", *kw("p4j-r9-aa", "10")),
]
if os.environ.get("PW_ONLY"):
    keep = os.environ["PW_ONLY"].split(",")
    CODECS = [c for k in keep for c in CODECS if c[0] == k]
if os.environ.get("PW_REVERSE") == "1":
    CODECS = CODECS[::-1]
COLS = ["file", "codec", "threads", "in", "out"]
for op in ("e", "d"):
    COLS += [f"{op}{k + 1}" for k in range(RUNS)] + [f"{op}_med", f"{op}_cpu", f"{op}_rss", f"{op}_fp"]

def timed(argv, env, out, mode):
    e = dict(os.environ); e.pop("KW_POLICY", None); e.pop("KW_THREADS", None); e.update(env)
    if os.path.exists(out): os.unlink(out)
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
    panels = [sys.argv[4]] if len(sys.argv) > 4 else [PANEL % p for p in ("quick", "rest")]
    for p in panels:
        files += [l.rstrip("\n").split("\t")[3] for l in open(p) if l.strip() and not l.startswith("#")]
    for path in files:
        todo = [c for c in CODECS if (path, c[0]) not in done]
        if not todo: continue
        frame = {c[0]: f"{TMP}/{i}.z" for i, c in enumerate(todo)}
        res = {c[0]: {"c": [], "d": []} for c in todo}
        for op in ("c", "d"):
            for r in range(RUNS):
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
                    med = sorted(rs, key=lambda x: x[0])[RUNS // 2]
                    row += [f"{x[0]:.3f}" for x in rs] + [f"{med[0]:.3f}", f"{med[1]:.3f}",
                            max(x[2] for x in rs), max(x[3] for x in rs)]
                f.write("\t".join(str(x) for x in row) + "\n")
        for fr in frame.values():
            if os.path.exists(fr): os.unlink(fr)
        print(f"T={T} {os.path.basename(path)[:40]} done", flush=True)

main()
