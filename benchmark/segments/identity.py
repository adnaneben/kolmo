#!/usr/bin/env python3
"""Show that this branch, with the KOLMO_T_REBUILD bit off (the default: KOLMO_REBUILD unset), writes main's exact bytes:
every corpus file and real tar, levels 1-9 and ultra (-U), -T 1 and -T 10, SHA-256 of each frame from both binaries.
Resumable (rows already in OUT are skipped); sizes and hashes only, no timing.

usage: identity.py MAIN_KOLMO BRANCH_KOLMO OUT.tsv   (env IDENTITY_JOBS, default 2; IDENTITY_LEVELS, e.g. "8 9 U",
default all; runs under nice -n 15)
"""
import concurrent.futures as cf, hashlib, os, subprocess, sys, threading

V = os.path.expanduser("~/Kolmo-Reviews/review-20261119T083610Z.J62kQD")
TARS = ["mkt/data/silesia.tar", "mkt/data/canterbury.tar", "review40b/work/item5/paxpipe.tar",
        "review40b/work/assess-R08/big.tar", "review40b/work/item5/bigmember.tar",
        "review40b/work/exec-R06R07/data/mix2g.tar"]
lock = threading.Lock()

def inputs():
    fs = []
    for d in ["corpus", "corpus-holdout", "corpus-domain", "mkt/data"]:
        for n in sorted(os.listdir(os.path.join(V, d))):
            p = os.path.join(d, n)
            if os.path.isfile(os.path.join(V, p)) and not n.startswith("MANIFEST") and p not in TARS: fs.append(p)
    return fs + TARS

def frame_hash(kolmo, level, t, path):
    h = hashlib.sha256(); n = 0
    pr = subprocess.Popen(["nice", "-n", "15", kolmo, level, "-T", str(t), "-c", path], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL)
    for b in iter(lambda: pr.stdout.read(1 << 22), b""): h.update(b); n += len(b)
    return (h.hexdigest(), n) if pr.wait() == 0 else ("FAILED", -1)

def job(main, branch, out, f, level, t):
    a = frame_hash(main, level, t, os.path.join(V, f)); b = frame_hash(branch, level, t, os.path.join(V, f))
    with lock, open(out, "a") as o:
        o.write("\t".join([f, level, str(t), str(a[1]), a[0], str(b[1]), b[0], "same" if a == b and a[1] >= 0 else "DIFF"]) + "\n")

if __name__ == "__main__":
    main, branch, out = sys.argv[1:4]
    done = set()
    if os.path.exists(out):
        for l in open(out): x = l.split("\t"); done.add((x[0], x[1], x[2]))
    levels = [f"-{x}" for x in os.environ.get("IDENTITY_LEVELS", "1 2 3 4 5 6 7 8 9 U").split()]
    todo = [(f, lv, t) for f in inputs() for lv in levels for t in (1, 10)
            if (f, lv, str(t)) not in done]
    todo.sort(key=lambda j: os.path.getsize(os.path.join(V, j[0])))          # small inputs first
    print(f"{len(todo)} jobs", flush=True)
    with cf.ThreadPoolExecutor(int(os.environ.get("IDENTITY_JOBS", "2"))) as ex:
        list(ex.map(lambda j: job(main, branch, out, *j), todo))
    print("identity: done", flush=True)
