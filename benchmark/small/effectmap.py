#!/usr/bin/env python3
"""Small-input effect map: per-call encode and decode time and max RSS of several builds (arms) of smallbench, cell by
cell, for the acceptance standard (fleet4/reports/A02.md; $V/formats/LANE_RULES.md "Timing scripts").

usage: effectmap.py --arm A=BIN --arm A2=BIN --arm B=BIN --out ROWS.tsv [--rounds 5] [--seed 1] [--threads 1,4,10]
                    [--levels 1-9] [--sizes 64,...,65536] [--control 1048576] [--sets sets.txt] [--maxload 8]

- A cell is (kind, size, level, threads); every size of --sizes, plus one control item per kind: the largest power of
  two up to --control that the kind's file holds.
  Items per run: 16 (8 at 64 KiB, 2 for the control); time per call is the best of at least 3 passes and 0.05 s. Each round runs every cell once for every arm: the cells shuffled with a fixed seed per round, the arm
  order rotated each round. A and A2 should be the same binary (the A/A control).
- Before EVERY run the 1-minute load is read; the run waits while it is at or above --maxload. The load before and
  after and a UTC timestamp go in the row.
- Each run is its own process (`/usr/bin/time -l` for max RSS): smallbench -H -m 0.05 for that one cell, Kolmo only.
  Its compress and decompress times (microseconds per call) are separate columns.
- Resumable: runs already in ROWS.tsv (same round, arm and cell) are skipped.
"""
import argparse
import datetime
import os
import random
import re
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
V = os.environ.get("V", "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD")
COLS = ["round", "arm", "kind", "size", "level", "threads", "items", "out_bytes", "hash", "ok", "c_us", "d_us",
        "max_rss", "load_before", "load_after", "utc", "order"]


def load1():
    try:
        out = subprocess.run(["sysctl", "-n", "vm.loadavg"], capture_output=True, text=True).stdout
        return float(out.split()[1])
    except Exception:
        return float(open("/proc/loadavg").read().split()[0])


def wait_quiet(maxload):
    l0 = load1()
    while l0 >= maxload:
        time.sleep(10)
        l0 = load1()
    return l0


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--arm", action="append", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--rounds", type=int, default=5)
    ap.add_argument("--seed", type=int, default=1)
    ap.add_argument("--threads", default="1,4,10")
    ap.add_argument("--levels", default="1-9")
    ap.add_argument("--sizes", default="64,256,1024,4096,16384,65536")
    ap.add_argument("--control", type=int, default=1 << 20)
    ap.add_argument("--sets", default=os.path.join(HERE, "sets.txt"))
    ap.add_argument("--maxload", type=float, default=8.0)
    a = ap.parse_args()
    arms = [x.split("=", 1) for x in a.arm]
    lo, _, hi = a.levels.partition("-")
    levels = list(range(int(lo), int(hi or lo) + 1))
    threads = [int(t) for t in a.threads.split(",")]
    sets = [l.strip() for l in open(a.sets) if l.strip() and not l.startswith("#")]
    sizes = [int(s) for s in a.sizes.split(",")]
    cells = []
    for spec in sets:
        kind = spec.split("=", 1)[0]
        # the control: the largest power of two up to --control that the kind's file holds (ghcn_test.csv is 600,000
        # bytes, so CSV's control is 512 KiB; a size the file cannot hold gives smallbench no item)
        fsize = os.path.getsize(os.path.join(V, spec.split("=", 1)[1].rsplit(":", 1)[0]))
        control = a.control
        while control > max(sizes) and control > fsize: control //= 2
        for size in sizes + ([control] if control > max(sizes) else []):
            for lv in levels:
                for t in threads:
                    cells.append((kind, spec, size, lv, t))
    done = set()
    if os.path.exists(a.out):
        for line in open(a.out).read().splitlines()[1:]:
            f = line.split("\t")
            done.add((f[0], f[1], f[2], f[3], f[4], f[5]))
    else:
        with open(a.out, "w") as o:
            o.write("\t".join(COLS) + "\n")
    total = a.rounds * len(cells) * len(arms)
    n = len(done)
    for rnd in range(1, a.rounds + 1):
        order = cells[:]
        random.Random(a.seed * 1000 + rnd).shuffle(order)
        rot = (rnd - 1) % len(arms)
        arm_order = arms[rot:] + arms[:rot]
        for kind, spec, size, lv, t in order:
            for arm, binpath in arm_order:
                key = (str(rnd), arm, kind, str(size), str(lv), str(t))
                if key in done:
                    continue
                l0 = wait_quiet(a.maxload)
                utc = datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ")
                path, cut = spec.split("=", 1)[1].rsplit(":", 1)
                cmd = ["/usr/bin/time", "-l", binpath, "-H", "-m", "0.05", "-c", "kolmo", "-s", str(size),
                       "-l", str(lv), "-T", str(t)]
                cmd += ["-n", "2" if size > max(sizes) else "8" if size >= 65536 else "16"]   # items per run
                cmd.append("%s=%s:%s" % (kind, os.path.join(V, path), cut))
                r = subprocess.run(cmd, capture_output=True, text=True)
                l1 = load1()
                rows = [x.split("\t") for x in r.stdout.strip().splitlines()[1:]]
                m = re.search(r"(\d+)\s+maximum resident set size", r.stderr)
                rss = m.group(1) if m else ""
                if r.returncode or len(rows) != 1:
                    print("run failed: %s rc=%d %s" % (" ".join(cmd), r.returncode, r.stderr[-300:]), file=sys.stderr)
                    sys.exit(1)
                f = rows[0]   # kind size coder level threads items raw out ratio c_us d_us c_kib d_kib ok hash frame
                row = [str(rnd), arm, kind, str(size), str(lv), str(t), f[5], f[7], f[14], f[13], f[9], f[10], rss,
                       "%.2f" % l0, "%.2f" % l1, utc, ",".join(x[0] for x in arm_order)]
                with open(a.out, "a") as o:
                    o.write("\t".join(row) + "\n")
                n += 1
                if n % 50 == 0:
                    print("%d / %d runs" % (n, total), file=sys.stderr, flush=True)
    print("complete: %d runs" % n, file=sys.stderr)


if __name__ == "__main__":
    main()
