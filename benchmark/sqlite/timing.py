#!/usr/bin/env python3
"""Timing of the SQLite route (codec 53) for the quiet-window queue: main against the route build, with an A/A arm.

    python3 -I benchmark/sqlite/timing.py CORPUS ROWS.jsonl MAIN_KOLMO SQL_KOLMO [ROUNDS]

Cells: eight databases of the corpus (20 KB to 11 MB) at -3, -9 and -U (the route runs at -U only). Arms: A main, A2
main again (A/A), B the route build. The route is behind the `e` switch (KOLMO_T_REBUILD): arm B runs with KOLMO_REBUILD=1 in the
environment, arms A and A2 without it, so MAIN_KOLMO and SQL_KOLMO may be the same binary (bit off = main, bit on = the
route; SQL_TIMING_B_REBUILD=0 runs B without the bit, for a build that routes at plain -U). Encode and decode at -T1,
-T4 and -T10, each separately under /usr/bin/time -l (wall, user+sys CPU, peak RSS). Rounds with the arm order rotated
and the cells shuffled (seeded per round); every timed run first waits for load1 < SQL_TIMING_LOAD_MAX (default 8), and
each row records the load before and after and the time. Every decode is checked by SHA-256. Rows already in ROWS.jsonl are skipped (resumable).
"""
import hashlib, json, os, random, re, subprocess, sys, tempfile, time

corpus, rows_path, kmain, ksql = sys.argv[1:5]
rounds = int(sys.argv[5]) if len(sys.argv) > 5 else 3
FILES = ["holdout/kv_tiny.db", "dev/kv_small_1k.db", "dev/users_1m.db", "dev/sensors_6m.db", "dev/energy.db",
         "holdout/dickens.db", "holdout/loghub_fts.db", "dev/orders_12m.db"]
LEVELS = ["-3", "-9", "-U"]          # the route runs at -U only; -3 and -9 must match main byte for byte
LOAD_MAX = float(os.environ.get("SQL_TIMING_LOAD_MAX", "8"))   # load1 gate, checked before every timed run
ARMS = [("A", kmain), ("A2", kmain), ("B", ksql)]
ENV_OFF = {k: v for k, v in os.environ.items() if k != "KOLMO_REBUILD"}
ENV_ON = dict(ENV_OFF, KOLMO_REBUILD="1") if os.environ.get("SQL_TIMING_B_REBUILD", "1") == "1" else ENV_OFF
ENV = {"A": ENV_OFF, "A2": ENV_OFF, "B": ENV_ON}
tmp = tempfile.mkdtemp()
done = set()
if os.path.exists(rows_path):
    for l in open(rows_path):
        r = json.loads(l); done.add((r["round"], r["file"], r["level"], r["arm"], r["op"], r["threads"]))


def load1():
    return float(subprocess.run(["sysctl", "-n", "vm.loadavg"], capture_output=True, text=True).stdout.split()[1])


def timed(cmd, out, env):
    with open(out, "wb") as o:
        p = subprocess.run(["/usr/bin/time", "-l"] + cmd, stdout=o, stderr=subprocess.PIPE, text=True, check=True, env=env)
    e = p.stderr
    real = float(re.search(r"([\d.]+) real", e).group(1)); user = float(re.search(r"([\d.]+) user", e).group(1))
    sys_ = float(re.search(r"([\d.]+) sys", e).group(1)); rss = int(re.search(r"(\d+)\s+maximum resident set size", e).group(1))
    return real, user + sys_, rss


def quiet():
    """wait until the machine is quiet; returns the load seen when the cell starts"""
    while True:
        l = load1()
        if l < LOAD_MAX:
            return l
        time.sleep(20)


for rnd in range(rounds):
    cells = [(f, lv) for f in FILES for lv in LEVELS]
    random.Random(rnd).shuffle(cells)
    arms = ARMS[rnd % 3:] + ARMS[:rnd % 3]
    for f, lv in cells:
        p = os.path.join(corpus, f); sha = hashlib.sha256(open(p, "rb").read()).hexdigest(); n = os.path.getsize(p)
        for arm, k in arms:
            frame = os.path.join(tmp, f"{arm}.kolmo")
            for t in (1, 4, 10):
                key = (rnd, f, lv, arm, "enc", t)
                if key in done:
                    continue
                l0 = quiet()
                real, cpu, rss = timed([k, f"-T{t}", "-q", lv, "-c", p], frame, ENV[arm])
                r = {"round": rnd, "file": f, "n": n, "level": lv, "arm": arm, "op": "enc", "threads": t, "wall": real,
                     "cpu": cpu, "rss": rss, "size": os.path.getsize(frame), "load0": l0, "load1": load1(), "at": round(time.time(), 1)}
                open(rows_path, "a").write(json.dumps(r) + "\n"); done.add(key)
            subprocess.run([k, "-T1", "-q", lv, "-c", p], stdout=open(frame, "wb"), check=True, env=ENV[arm])
            for t in (1, 4, 10):
                key = (rnd, f, lv, arm, "dec", t)
                if key in done:
                    continue
                dec = os.path.join(tmp, "d")
                l0 = quiet()
                real, cpu, rss = timed([k, f"-T{t}", "-q", "-d", "-c", frame], dec, ENV[arm])
                ok = hashlib.sha256(open(dec, "rb").read()).hexdigest() == sha
                r = {"round": rnd, "file": f, "n": n, "level": lv, "arm": arm, "op": "dec", "threads": t, "wall": real,
                     "cpu": cpu, "rss": rss, "sha_ok": ok, "load0": l0, "load1": load1(), "at": round(time.time(), 1)}
                open(rows_path, "a").write(json.dumps(r) + "\n"); done.add(key)
                if not ok:
                    print("DECODE MISMATCH", r, flush=True)
