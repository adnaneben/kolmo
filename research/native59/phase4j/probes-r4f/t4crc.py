# CLAUDE 2026-12-18 (lane R4F): new file, measurement only (NOT official timing). Task 2 of lanes/R4F.md: four-thread
# encode wall time of the 12 larger panel files (bench/panel-rest.tsv) for binaries given as NAME=PATH, interleaved
# per file and run (A B C A B C ...), RUNS runs each, wall time by time.perf_counter() around the whole process.
# Prints per binary and policy: sum over files of the median, of the minimum, and the per-file medians.
#   python3 -I t4crc.py RUNS POLICIES NAME=PATH [NAME=PATH ...]     (POLICIES e.g. 8,9,10)
import os, statistics, subprocess, sys, time

RUNS, POL = int(sys.argv[1]), [int(p) for p in sys.argv[2].split(",")]
BINS = [a.split("=", 1) for a in sys.argv[3:]]
PANEL = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/panel-rest.tsv"
TMP = "/private/tmp/claude-501/s/022577916842/scratchpad/r4f/t4"
os.makedirs(TMP, exist_ok=True)
files = [l.rstrip("\n").split("\t")[3] for l in open(PANEL) if l.strip()]
t = {}
for p in POL:
    for f in files:
        outs = {}
        for r in range(RUNS):
            for name, path in BINS:
                o = os.path.join(TMP, name + ".kwb")
                env = dict(os.environ, KW_POLICY=str(p), KW_THREADS="4")
                t0 = time.perf_counter(); subprocess.run([path, "c", f, o], env=env, check=True)
                t.setdefault((name, p, f), []).append(time.perf_counter() - t0)
                outs[name] = open(o, "rb").read()
        assert len(set(outs.values())) == 1, f"frames differ: {f} p{p}"
for p in POL:
    for name, _ in BINS:
        med = sum(statistics.median(t[(name, p, f)]) for f in files)
        mn = sum(min(t[(name, p, f)]) for f in files)
        per = " ".join(f"{statistics.median(t[(name, p, f)]):.3f}" for f in files)
        print(f"p{p}\t{name}\tsum-median {med:.4f} s\tsum-min {mn:.4f} s\tper-file {per}")
print("files: " + " ".join(os.path.basename(f) for f in files))
