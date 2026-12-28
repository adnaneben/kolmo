#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Re-runs chosen (file, policy) cells of probes-r7c/peaks.py with
# more runs, the binaries alternated (A B, then B A, ...), to see whether a large change of the max over three runs is
# the change or the run-to-run spread: prints every run's ru_maxrss (KiB) per binary, the max, the median, and how many
# runs land in each 1 MiB band.
#   peakcells.py THREADS RUNS BIN_A BIN_B FILE:POLICY...
import subprocess, sys, os, statistics
thr, runs, a, b = sys.argv[1], int(sys.argv[2]), sys.argv[3], sys.argv[4]
P = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/"
files = {}
for pf in ("panel-quick.tsv", "panel-rest.tsv"):
    for ln in open(P + pf):
        if ln.strip() and not ln.startswith("#"):
            p = ln.rstrip("\n").split("\t")[3]; files[os.path.basename(p)] = p
out = "/private/tmp/claude-501/s/022577916842/scratchpad/bf/pk.o"
for cell in sys.argv[5:]:
    name, pol = cell.rsplit(":", 1)
    env = dict(os.environ, KW_POLICY=pol, KW_THREADS=thr)
    res = {a: [], b: []}
    for k in range(runs):
        for x in ((a, b) if k % 2 == 0 else (b, a)):
            r = subprocess.run(["/usr/bin/time", "-l", x, "c", files[name], out], env=env, stdout=subprocess.DEVNULL,
                               stderr=subprocess.PIPE, check=True).stderr.decode()
            res[x].append(int([l for l in r.split("\n") if "maximum resident set size" in l][0].split()[0]) // 1024)
    for x in (a, b):
        v = res[x]
        print("%-36s p%-2s T%s %-8s max %6d median %6d runs %s" % (name, pol, thr, os.path.basename(x), max(v),
                                                                 statistics.median(v), " ".join(map(str, v))), flush=True)
os.path.exists(out) and os.remove(out)
