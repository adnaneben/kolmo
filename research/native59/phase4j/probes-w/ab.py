# CLAUDE 2026-12-24 (lane W): new file, measurement only (development proxy, not timing). Interleaved A/B cycles of
# kwrap.h command lines on single files, one thread: for each FILE and each POLICY the frame is written once by the
# first binary; then, REPS times in turn, every binary encodes FILE (mode enc) or decodes that frame (mode dec), and the
# cycles, instructions and peak footprint of each run are read from /usr/bin/time -l. Prints one line per file, policy
# and binary: the minimum and the median cycles per input byte, instructions per byte, and the change of the median
# against the first binary. Frames of every binary are compared with the first's (enc) and outputs with the input (dec).
#   python3 -I ab.py enc|dec POLICY REPS FILE[,FILE...] BIN [BIN...]
import os, re, subprocess, sys, tempfile, statistics, filecmp

mode, pol, reps, files, bins = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4].split(","), sys.argv[5:]
TMP = tempfile.mkdtemp(dir=os.environ.get("AB_TMP", "/private/tmp/claude-501/s/022577916842/scratchpad/laneW"))


def timed(args, env):
    r = subprocess.run(["/usr/bin/time", "-l"] + args, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    e = r.stderr.decode()
    g = lambda pat: int((re.search(pat, e) or [0, 0])[1])
    if r.returncode:
        raise SystemExit(f"failed: {args}\n{e}")
    return g(r"(\d+)\s+cycles elapsed"), g(r"(\d+)\s+instructions retired"), g(r"(\d+)\s+peak memory footprint")


env = dict(os.environ, KW_THREADS="1", KW_POLICY=pol)
for f in files:
    n = os.path.getsize(f)
    fr = os.path.join(TMP, "frame")
    subprocess.run([bins[0], "c", f, fr], env=env, check=True)
    res = {b: [] for b in bins}
    for r in range(reps):
        for b in (bins if r % 2 == 0 else bins[::-1]):
            if mode == "enc":
                o = os.path.join(TMP, "e")
                res[b].append(timed([b, "c", f, o], env))
                if not filecmp.cmp(o, fr, shallow=False):
                    raise SystemExit(f"DIFFERENT FRAME {b} {f}")
            else:
                o = os.path.join(TMP, "d")
                res[b].append(timed([b, "d", fr, o], env))
                if not filecmp.cmp(o, f, shallow=False):
                    raise SystemExit(f"WRONG DECODE {b} {f}")
    base = statistics.median(c for c, _, _ in res[bins[0]])
    for b in bins:
        cy = [c for c, _, _ in res[b]]
        med = statistics.median(cy)
        print(f"{os.path.basename(f)}\tp{pol}\t{mode}\t{os.path.basename(b)}\tmin {min(cy)/n:.2f}\tmed {med/n:.2f} c/B"
              f"\tinstr {statistics.median(i for _, i, _ in res[b])/n:.1f}/B\tpeak {max(p for _, _, p in res[b])/1048576:.2f} MiB"
              f"\t{100*(med/base-1):+.2f}%", flush=True)
for x in os.listdir(TMP):
    os.remove(os.path.join(TMP, x))
os.rmdir(TMP)
