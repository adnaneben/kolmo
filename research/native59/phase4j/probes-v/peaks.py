# CLAUDE 2026-12-24 (lane V): new file, test only. Encoder peaks per file, old against new: for every panel file,
# every policy in POLICIES and thread count in THREADS, REPS encodes of each binary (alternated) under
# /usr/bin/time -l; the maximum of "maximum resident set size" and of "peak memory footprint" over the runs. One TSV
# row per file, policy and thread count: file, bytes, policy, threads, old rss, new rss, old footprint, new footprint
# (bytes); a summary on stderr (largest new - old difference).
#   python3 -I peaks.py OLDBIN NEWBIN PANEL.tsv... > peaks.tsv     (env POLICIES "8 10", THREADS "1 4", REPS 3)
import os, re, subprocess, sys, tempfile
OLD, NEW = sys.argv[1], sys.argv[2]
POL = os.environ.get("POLICIES", "8 10").split(); THR = os.environ.get("THREADS", "1 4").split()
REPS = int(os.environ.get("REPS", "3"))
tmp = tempfile.mkdtemp(prefix="vpeaks.", dir=os.environ.get("PEAK_TMP", "/private/tmp/claude-501/s/022577916842/scratchpad"))
files = [l.rstrip("\n").split("\t")[3] for p in sys.argv[3:] for l in open(p) if l.strip()]
worst = (-1 << 62, "")
print("file\tbytes\tpolicy\tthreads\told_rss\tnew_rss\told_fp\tnew_fp")
for f in files:
    for p in POL:
        for t in THR:
            m = {OLD: [0, 0], NEW: [0, 0]}
            for r in range(REPS):
                for b in ((OLD, NEW) if r % 2 == 0 else (NEW, OLD)):
                    o = os.path.join(tmp, "o")
                    e = subprocess.run(["/usr/bin/time", "-l", b, "c", f, o], capture_output=True, text=True,
                                       env=dict(os.environ, KW_POLICY=p, KW_THREADS=t)).stderr
                    rss = int(re.search(r"(\d+)\s+maximum resident set size", e)[1])
                    fp = int(re.search(r"(\d+)\s+peak memory footprint", e)[1])
                    m[b] = [max(m[b][0], rss), max(m[b][1], fp)]
                    os.remove(o)
            print(f"{os.path.basename(f)}\t{os.path.getsize(f)}\t{p}\t{t}\t{m[OLD][0]}\t{m[NEW][0]}\t{m[OLD][1]}\t{m[NEW][1]}",
                  flush=True)
            d = max(m[NEW][0] - m[OLD][0], m[NEW][1] - m[OLD][1])
            if d > worst[0]: worst = (d, f"{os.path.basename(f)} policy {p} threads {t}")
os.rmdir(tmp)
print(f"peaks: largest new - old (rss or footprint): {worst[0]} bytes ({worst[1]})", file=sys.stderr)
