#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
#
# devdec.py: development decode-only A/B of whole command-line binaries on the 30 panel files (no lock needed).
#
# WHAT: compresses every panel file once with the first binary (KW_POLICY, default 10 = fast; KW_THREADS, default 1;
#       every arm's encoder is the same machine code, so the frame is the same), then for ROUNDS rounds decodes it with
#       every arm, the arm order rotating per round and reversed in odd rounds, under `/usr/bin/time -l` (cycles,
#       instructions, peak footprint). Checks every decode by SHA-256. Prints per arm the sum over files of the
#       per-file MEDIAN cycles, for the 30 files and for the 29 without corpus-grp3.bzip2.zip, the change against the
#       first arm, webster alone, and the peak footprint maximum; rows go to OUT.tsv.
#       Development proxy only (kernel counters, shared machine), not a bench.py session.
#       STAT=min (environment) takes the per-file minimum over rounds instead of the median.
# WHO:  Claude, 2026-12-26, lane DC (round 8). New file.
#
# Usage: devdec.py OUT.tsv ROUNDS name=bin [name=bin ...]
import hashlib, os, re, statistics, subprocess, sys, tempfile

B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
pol = os.environ.get("KW_POLICY", "10")
thr = os.environ.get("KW_THREADS", "1")
agg = min if os.environ.get("STAT") == "min" else statistics.median

def sha(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""): h.update(b)
    return h.hexdigest()

def timed(cmd, env):
    p = subprocess.run(["/usr/bin/time", "-l"] + cmd, env=env, capture_output=True, text=True)
    if p.returncode: raise SystemExit("failed: %s\n%s" % (cmd, p.stderr))
    g = lambda k: int(re.search(r"(\d+)\s+" + k, p.stderr).group(1))
    return g("cycles elapsed"), g("instructions retired"), g("peak memory footprint")

def main():
    out, rounds = sys.argv[1], int(sys.argv[2])
    arms = [a.split("=", 1) for a in sys.argv[3:]]
    files = []
    for pan in ("panel-quick.tsv", "panel-rest.tsv"):
        for l in open(os.path.join(B, pan)):
            c = l.rstrip("\n").split("\t")
            if len(c) >= 4 and not l.startswith("#"): files.append(c[3])
    env = dict(os.environ, KW_POLICY=pol, KW_THREADS=thr)
    tmp = tempfile.mkdtemp(dir="/private/tmp/claude-501/s/022577916842/scratchpad/dc")
    res = {n: {} for n, _ in arms}
    with open(out, "a") as fo:
        for fi, f in enumerate(files):
            z = os.path.join(tmp, "f.kw")
            subprocess.run(["nice", "-n", "10", arms[0][1], "c", f, z], env=env, check=True)
            h = sha(f)
            n = os.path.getsize(f)
            for r in range(rounds):
                order = arms[(r + fi) % len(arms):] + arms[:(r + fi) % len(arms)]
                if r % 2: order = order[::-1]
                for name, b in order:
                    o = os.path.join(tmp, "f.out")
                    load = os.getloadavg()[0]
                    cy, ins, mem = timed(["nice", "-n", "10", b, "d", z, o], env)
                    if sha(o) != h: raise SystemExit("WRONG decode %s %s" % (name, f))
                    os.unlink(o)
                    res[name].setdefault(f, []).append((cy, ins, mem))
                    fo.write("\t".join(map(str, [os.path.basename(f), n, name, r, "%.2f" % load, cy, ins, mem])) + "\n")
                    fo.flush()
            os.unlink(z)
            print("# %d %s load %.2f" % (fi + 1, os.path.basename(f), os.getloadavg()[0]), flush=True)
    os.rmdir(tmp)
    sz = {f: os.path.getsize(f) for f in files}
    def tot(name, keep):
        c = sum(agg([x[0] for x in res[name][f]]) for f in files if keep(f))
        i = sum(agg([x[1] for x in res[name][f]]) for f in files if keep(f))
        return c, i
    all30 = lambda f: True
    f29 = lambda f: "corpus-grp3.bzip2.zip" not in f
    web = lambda f: os.path.basename(f) == "webster"
    n30, n29 = sum(sz.values()), sum(v for f, v in sz.items() if f29(f))
    base = {k: tot(arms[0][0], s) for k, s in (("30", all30), ("29", f29), ("web", web))}
    print("arm\t30 c/B\tvs\t29 c/B\tvs\twebster c/B\tvs\t29 i/B\tpeak KiB max")
    for name, _ in arms:
        row = [name]
        for k, s, nn in (("30", all30, n30), ("29", f29, n29), ("web", web, None)):
            c, i = tot(name, s)
            d = nn or sum(sz[f] for f in files if s(f))
            row += ["%.2f" % (c / d), "%+.2f%%" % (100 * (c / base[k][0] - 1))]
        row.append("%.1f" % (tot(name, f29)[1] / n29))
        row.append("%d" % (max(max(x[2] for x in v) for v in res[name].values()) // 1024))
        print("\t".join(row))

main()
