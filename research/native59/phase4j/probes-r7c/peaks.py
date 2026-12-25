#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Exact per-run peaks of several bench binaries on the 30 panel
# files: for each file, policy and side, every binary runs RUNS times in alternated order (ABC.., then reversed);
# /usr/bin/time -l gives ru_maxrss and the peak footprint in bytes. Decodes are checked with cmp; each binary decodes
# its own frame (the frames are identical, checked once per file and policy against the first binary's).
#   peaks.py OUT.tsv SIDE(c|d) THREADS POLICIES(7,8,..) RUNS BIN...        (rows: file pol side thr bin run rss fp)
import os, subprocess, sys, tempfile, filecmp
B = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"
out, side, thr, pols, runs = sys.argv[1], sys.argv[2], int(sys.argv[3]), [int(p) for p in sys.argv[4].split(",")], int(sys.argv[5])
bins = sys.argv[6:]
files = []
for pf in ("panel-quick.tsv", "panel-rest.tsv"):
    for ln in open(os.path.join(B, pf)):
        if ln.strip() and not ln.startswith("#"):
            files.append(ln.rstrip("\n").split("\t")[3])
tmp = tempfile.mkdtemp(prefix="r7c-peaks-", dir=os.environ.get("TMPDIR"))
def timed(cmd, env):
    r = subprocess.run(["/usr/bin/time", "-l"] + cmd, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    e = r.stderr.decode()
    g = lambda key: int([l for l in e.split("\n") if key in l][0].split()[0])
    return r.returncode, g("maximum resident set size"), g("peak memory footprint")
f = open(out, "a")
bad = 0
for path in files:
    name = os.path.basename(path)
    for pol in pols:
        env = dict(os.environ, KW_POLICY=str(pol), KW_THREADS=str(thr))
        frames = {}
        if side == "d":
            for b in bins:
                z = os.path.join(tmp, os.path.basename(b) + ".z")
                subprocess.run([b, "c", path, z], env=dict(env, KW_THREADS="4"), check=True)
                frames[b] = z
            for b in bins[1:]:
                if not filecmp.cmp(frames[bins[0]], frames[b], shallow=False):
                    print("FRAME DIFFERS", name, pol, b); bad = 1
        order = []
        for k in range(runs):
            order += bins if k % 2 == 0 else bins[::-1]
        for k, b in enumerate(order):
            o = os.path.join(tmp, "o")
            if side == "c":
                rc, rss, fp = timed([b, "c", path, o], env)
            else:
                rc, rss, fp = timed([b, "d", frames[b], o], env)
                if rc == 0 and not filecmp.cmp(path, o, shallow=False):
                    rc = 99
            if rc:
                print("FAIL", name, pol, b, rc); bad = 1
            f.write("%s\t%d\t%s\t%d\t%s\t%d\t%d\t%d\n" % (name, pol, side, thr, os.path.basename(b), k, rss, fp))
        f.flush()
for x in os.listdir(tmp):
    os.unlink(os.path.join(tmp, x))
os.rmdir(tmp)
print("peaks.py done", "FAIL" if bad else "ok")
sys.exit(bad)
