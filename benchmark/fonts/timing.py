#!/usr/bin/env python3
"""Timing of the font route (R19, codec 54), for the quiet-window queue (run through tools/timed.sh).

Arms: A = Kolmo main, A2 = main again (A/A), B = this build. Cells: the files of CELLS (one per line) x levels
3, 5, 9, U. Encode at -T1, -T4, -T10 and decode at -T1, -T4, -T10, each separately under /usr/bin/time -l (wall,
user+sys CPU, peak RSS). Every decode is compared with the input by SHA-256. ROUNDS interleaved rounds, the arm order
rotated each round; a round waits for load1 < 12. One JSON row per measurement, appended to OUT (resumable: rows
already in OUT are skipped).

usage: timing.py MAIN BUILD CELLS OUT [ROUNDS]
"""
import hashlib, json, os, subprocess, sys, tempfile, time

MAIN, BUILD, CELLS, OUT = sys.argv[1:5]
ROUNDS = int(sys.argv[5]) if len(sys.argv) > 5 else 3
ARMS = [("A", MAIN), ("A2", MAIN), ("B", BUILD)]
LEVELS = ["3", "5", "9", "U"]
THREADS = [1, 4, 10]


def timed(cmd, out_path):
    with open(out_path, "wb") as o:
        p = subprocess.run(["/usr/bin/time", "-l"] + cmd, stdout=o, stderr=subprocess.PIPE)
    err = p.stderr.decode(errors="replace").split("\n")
    wall = user = sys_ = rss = None
    for line in err:
        f = line.split()
        if len(f) >= 6 and f[1] == "real":
            wall, user, sys_ = float(f[0]), float(f[2]), float(f[4])
        elif "maximum resident set size" in line:
            rss = int(f[0])
    return p.returncode, wall, (user or 0) + (sys_ or 0), rss


def load1():
    return os.getloadavg()[0]


def main():
    files = [l.strip() for l in open(CELLS) if l.strip()]
    done = set()
    if os.path.exists(OUT):
        for l in open(OUT):
            r = json.loads(l)
            done.add((r["round"], r["arm"], r["file"], r["level"], r["op"], r["threads"]))
    tmp = tempfile.mkdtemp()
    for rnd in range(ROUNDS):
        while load1() >= 12:
            time.sleep(30)
        arms = ARMS[rnd % 3:] + ARMS[:rnd % 3]
        for f in files:
            sha = hashlib.sha256(open(f, "rb").read()).hexdigest()
            for lv in LEVELS:
                for arm, binp in arms:
                    z = os.path.join(tmp, "z")
                    for op in ("enc", "dec"):
                        for t in THREADS:
                            key = (rnd, arm, os.path.basename(f), lv, op, t)
                            if key in done:
                                continue
                            if op == "enc":
                                rc, wall, cpu, rss = timed([binp, "-" + lv, "-T%d" % t, "-c", f], z)
                                size = os.path.getsize(z)
                                ok = rc == 0
                            else:
                                d = os.path.join(tmp, "d")
                                rc, wall, cpu, rss = timed([binp, "-d", "-T%d" % t, "-c", z], d)
                                ok = rc == 0 and hashlib.sha256(open(d, "rb").read()).hexdigest() == sha
                                size = os.path.getsize(d)
                            row = {"round": rnd, "arm": arm, "file": os.path.basename(f), "bytes": os.path.getsize(f),
                                   "level": lv, "op": op, "threads": t, "wall": wall, "cpu": cpu, "rss": rss,
                                   "out": size, "ok": ok, "load1": load1()}
                            with open(OUT, "a") as o:
                                o.write(json.dumps(row) + "\n")
                    # the encoder of round 0 at T1 wrote z last for T10; decode reads the T10 frame (identical bytes)


if __name__ == "__main__":
    main()
