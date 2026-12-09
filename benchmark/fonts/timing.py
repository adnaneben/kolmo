#!/usr/bin/env python3
"""Timing of the font route (R19, codec 54), for the quiet-window queue (run through tools/timed.sh).

Arms: A = Kolmo main, A2 = main again (A/A), B = this build. Cells: the files of CELLS (one per line) x levels
LEVELS (default 3, 9, U: the route runs at U only; 3 and 9 check that the build costs nothing there). Each round visits
the cells in an order shuffled with a fixed seed (SEED + round), so file order does not track load drift, and waits for
load1 < LOAD (default 12) before every cell (at most 20 minutes; the row records the load). Within a cell the arm
order rotates with the round and the cell. Encode at -T1, -T4, -T10 and decode at -T1, -T4, -T10, each separately under
/usr/bin/time -l (wall, user+sys CPU, peak RSS). Every decode is compared with the input by SHA-256. One JSON row per measurement, appended to
OUT (resumable: rows already in OUT are skipped).

usage: timing.py MAIN BUILD CELLS OUT [ROUNDS] [SEED] [LOAD] [LEVELS, e.g. 9,U]
"""
import hashlib, json, os, random, subprocess, sys, tempfile, time

# The font route is opt-in (KOLMO_T_REBUILD, which the CLI sets from KOLMO_REBUILD=1). Every arm gets the variable;
# main has no such switch and ignores it.
os.environ["KOLMO_REBUILD"] = "1"

MAIN, BUILD, CELLS, OUT = sys.argv[1:5]
ROUNDS = int(sys.argv[5]) if len(sys.argv) > 5 else 3
SEED = int(sys.argv[6]) if len(sys.argv) > 6 else 19
LOAD = float(sys.argv[7]) if len(sys.argv) > 7 else 12
ARMS = [("A", MAIN), ("A2", MAIN), ("B", BUILD)]
LEVELS = sys.argv[8].split(",") if len(sys.argv) > 8 else ["3", "9", "U"]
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
    shas = {}
    for rnd in range(ROUNDS):
        cells = [(f, lv) for f in files for lv in LEVELS]
        random.Random(SEED + rnd).shuffle(cells)
        for ci, (f, lv) in enumerate(cells):
            k = (rnd + ci) % 3
            arms = ARMS[k:] + ARMS[:k]
            todo = [(arm, op, t) for arm, _ in arms for op in ("enc", "dec") for t in THREADS
                    if (rnd, arm, os.path.basename(f), lv, op, t) not in done]
            if not todo:
                continue
            waited = 0
            while load1() >= LOAD and waited < 1200:
                time.sleep(15)
                waited += 15
            if f not in shas:
                shas[f] = hashlib.sha256(open(f, "rb").read()).hexdigest()
            sha = shas[f]
            for arm, binp in arms:
                z = os.path.join(tmp, "z")
                fresh = False                                 # z holds this arm's frame of this cell
                for op in ("enc", "dec"):
                    for t in THREADS:
                        key = (rnd, arm, os.path.basename(f), lv, op, t)
                        if key in done:
                            continue
                        if op == "enc":
                            rc, wall, cpu, rss = timed([binp, "-" + lv, "-T%d" % t, "-c", f], z)
                            size = os.path.getsize(z)
                            ok = rc == 0
                            fresh = True
                        else:
                            if not fresh:
                                fresh = True
                                timed([binp, "-" + lv, "-T%d" % THREADS[-1], "-c", f], z)   # resumed: recreate the frame
                            d = os.path.join(tmp, "d")
                            rc, wall, cpu, rss = timed([binp, "-d", "-T%d" % t, "-c", z], d)
                            ok = rc == 0 and hashlib.sha256(open(d, "rb").read()).hexdigest() == sha
                            size = os.path.getsize(d)
                        row = {"round": rnd, "cell": ci, "arm": arm, "file": os.path.basename(f),
                               "bytes": os.path.getsize(f), "level": lv, "op": op, "threads": t, "wall": wall,
                               "cpu": cpu, "rss": rss, "out": size, "ok": ok, "load1": load1(), "waited": waited}
                        with open(OUT, "a") as o:
                            o.write(json.dumps(row) + "\n")
                        done.add(key)
                # decode reads the T10 frame of this arm (the encodings at T1/T4/T10 are identical bytes)


if __name__ == "__main__":
    main()
