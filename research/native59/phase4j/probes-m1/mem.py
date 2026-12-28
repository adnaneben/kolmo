#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code. Encoder (and optionally decoder) peaks of phase4j builds,
# measurement only (plan/ROUND6.md, lane M1 step 0a and the 30-file peak tables).
#   mem.py OUT.tsv REPS THREADS POLICIES ENVSETS BIN[,BIN...] FILE...
# For every file, threads value (comma list), policy (comma list, KW_POLICY), env set (comma list: "def" = as is,
# "nlc" = MallocLargeCache=0 in the environment) and binary: REPS encodes under /usr/bin/time -l (no shell), the
# binaries alternated per repetition (order reversed on odd repetitions). Recorded: the MAXIMUM over the repetitions
# of ru_maxrss ("maximum resident set size") and peak footprint, the median wall, the smallest instruction count and
# (last column) the smallest cycle count, the
# frame's bytes and sha256 prefix; with DEC=1 also one decode per cell, its peaks, and a cmp round-trip check.
import hashlib, os, subprocess, sys
OUT, REPS, TH, POL, ENVS, BINS = sys.argv[1], int(sys.argv[2]), sys.argv[3].split(","), sys.argv[4].split(","), \
    sys.argv[5].split(","), sys.argv[6].split(",")
FILES = sys.argv[7:]
TMP = os.environ.get("TMP_M1", "/private/tmp/claude-501/s/022577916842/scratchpad/m1")
DEC = os.environ.get("DEC") == "1"
os.makedirs(TMP, exist_ok=True)


def run(argv, env):
    e = dict(os.environ)
    for k in ("KW_POLICY", "KW_THREADS", "MallocLargeCache"):
        e.pop(k, None)
    e.update(env)
    r = subprocess.run(["/usr/bin/time", "-l"] + argv, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    err = r.stderr.decode("utf-8", "replace")
    if r.returncode:
        raise SystemExit(f"FAILED rc={r.returncode}: {argv}\n{err}")
    v = {}
    for line in err.splitlines():
        p = line.split()
        if len(p) >= 2 and p[0].isdigit():
            v[" ".join(p[1:])] = int(p[0])
        if "real" in p:
            v["real"] = float(p[0])
    return v["real"], v["maximum resident set size"], v["peak memory footprint"], v.get("instructions retired", 0), \
        v.get("cycles elapsed", 0)


new = not os.path.exists(OUT)
f = open(OUT, "a")
if new:
    f.write("file\tbin\tpolicy\tthreads\tenv\tin\tout\tsha\te_wall\te_rss\te_fp\te_ins\td_rss\td_fp\te_cyc\n")
for path in FILES:
    for t in TH:
        for pol in POL:
            for es in ENVS:
                env = {"KW_THREADS": t, "KW_POLICY": pol}
                if es == "nlc":
                    env["MallocLargeCache"] = "0"
                res = {b: [] for b in BINS}
                for r in range(REPS):
                    for b in (BINS if r % 2 == 0 else BINS[::-1]):
                        fr = f"{TMP}/{os.path.basename(b)}.z"
                        res[b].append(run([b, "c", path, fr], env))
                for b in BINS:
                    fr = f"{TMP}/{os.path.basename(b)}.z"
                    sha = hashlib.sha256(open(fr, "rb").read()).hexdigest()[:16]
                    dr = df = ""
                    if DEC:
                        x = f"{TMP}/x"
                        _, dr, df, _, _ = run([b, "d", fr, x], env)
                        if subprocess.run(["cmp", "-s", x, path]).returncode:
                            raise SystemExit(f"ROUNDTRIP {b} {path}")
                        os.unlink(x)
                    rs = res[b]
                    walls = sorted(x[0] for x in rs)
                    f.write("\t".join(str(x) for x in [
                        os.path.basename(path), os.path.basename(b), pol, t, es, os.path.getsize(path),
                        os.path.getsize(fr), sha, f"{walls[len(walls) // 2]:.3f}", max(x[1] for x in rs),
                        max(x[2] for x in rs), min(x[3] for x in rs), dr, df, min(x[4] for x in rs)]) + "\n")
                    f.flush()
                    os.unlink(fr)
        print(f"{os.path.basename(path)} T={t} done", flush=True)
