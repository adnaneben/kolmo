#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane T): new file, not Codex code. ROUND5.md lane T step 0b: what would smaller blocks buy?
# No codec change: each of the 7 panel files above 8 MiB is cut into k equal slices and every slice is coded ON ITS
# OWN by the frozen bench binary (one block per slice, since a slice is at most 32 MiB), one thread.
#   schemes: one (the whole file, today's frame), k2 (two equal slices; only for files of 32-64 MiB), cap24, cap16,
#            cap12, cap8 (k = ceil(n / cap) equal slices)
#   presets: lite (every scheme); mix and fast (one, cap24, cap16: the data for a memory-matched mode, MM step 0)
# Per slice: bytes, encode/decode instructions and cycles, peak footprint and max RSS (/usr/bin/time -l), minimum of
# REPS runs for cycles. A k-slice total equals a k-block frame apart from container and header bytes: the k files
# carry (k-1) * 40 bytes more (kwrap container 24 + P4J header 16 each), which the summary subtracts, and (k-1)
# process start-ups, measured on a 1 KiB file and subtracted from the cycle totals (column *_adj).
#   python3 -I slices.py BIN OUT.tsv [FILE...]
import os, subprocess, sys, math
BIN, OUT = sys.argv[1], sys.argv[2]
C = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/"
FILES = sys.argv[3:] or [C + "corpus/webster", C + "corpus/akiyo_cif.y4m",
    C + "formats/weights/corpus/dev/real_devstral_vblk0.gguf",
    C + "formats/columnar/corpus/dev/owid_co2.uncompressed.feather", C + "corpus/SRR835775.fastq",
    C + "formats/sqlite/corpus/dev/owid_co2.db", C + "formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf"]
TMP = os.environ.get("TMP_T", "/private/tmp/claude-501/s/022577916842/scratchpad/t/slices")
REPS = int(os.environ.get("REPS", "3"))
POL = {"lite": 8, "mix": 9, "fast": 10}
MiB = 1 << 20
os.makedirs(TMP, exist_ok=True)

def timed(args, env):
    r = subprocess.run(["/usr/bin/time", "-l", "nice", "-n", "10"] + args, env=env, capture_output=True, text=True)
    if r.returncode: sys.exit("failed: %s\n%s" % (args, r.stderr))
    v = {}
    for line in r.stderr.splitlines():
        p = line.split()
        if len(p) >= 2 and p[0].isdigit():
            key = " ".join(p[1:])
            v[key] = int(p[0])
    return v["instructions retired"], v["cycles elapsed"], v["peak memory footprint"], v["maximum resident set size"]

def run(path, preset):
    env = dict(os.environ, KW_POLICY=str(POL[preset]), KW_THREADS="1")
    f, o = TMP + "/f", TMP + "/o"
    best = None
    for _ in range(REPS):
        e = timed([BIN, "c", path, f], env)
        d = timed([BIN, "d", f, o], env)
        if open(o, "rb").read() != open(path, "rb").read(): sys.exit("roundtrip failed " + path)
        if best is None: best = [e, d]
        else:
            best[0] = (min(best[0][0], e[0]), min(best[0][1], e[1]), max(best[0][2], e[2]), max(best[0][3], e[3]))
            best[1] = (min(best[1][0], d[0]), min(best[1][1], d[1]), max(best[1][2], d[2]), max(best[1][3], d[3]))
    z = os.path.getsize(f)
    os.remove(f); os.remove(o)
    return z, best[0], best[1]

# process start-up: a 1 KiB file (kept out of the slice sums)
small = TMP + "/one-kib"
open(small, "wb").write(bytes(range(256)) * 4)
start = {p: run(small, p) for p in POL}

out = open(OUT, "w")
out.write("file\tn\tscheme\tk\tpreset\tslice\tslice_bytes\tout\te_instr\te_cyc\te_fp\te_rss\td_instr\td_cyc\td_fp\td_rss\n")
for p in POL:
    z, e, d = start[p]
    out.write("startup-1KiB\t1024\tone\t1\t%s\t0\t1024\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n" % ((p, z) + e + d))
out.flush()
for path in FILES:
    data = open(path, "rb").read()
    n = len(data)
    schemes = [("one", 1)]
    if 32 * MiB < n <= 64 * MiB: schemes.append(("k2", 2))
    for cap in (24, 16, 12, 8):
        k = math.ceil(n / (cap * MiB))
        if k > 1: schemes.append(("cap%d" % cap, k))
    for name, k in schemes:
        presets = ["lite"] + (["mix", "fast"] if name in ("one", "cap24", "cap16") else [])
        size = (n + k - 1) // k
        for i in range(k):
            sl = TMP + "/slice"
            if k == 1: sl = path
            else: open(sl, "wb").write(data[i * size:(i + 1) * size])
            for p in presets:
                z, e, d = run(sl, p)
                out.write("%s\t%d\t%s\t%d\t%s\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\t%d\n" %
                          ((os.path.basename(path), n, name, k, p, i, min(size, n - i * size), z) + e + d))
                out.flush()
            if k > 1: os.remove(sl)
out.close()
print("SLICES DONE")
