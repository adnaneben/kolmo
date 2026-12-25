# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): copy of probes-d1/peaks_d1.py with the scratch folder r7/peaks (test only).
# CLAUDE 2026-12-24 (lane D1): lane R5's probes-r5/peaks.py with its own temporary folder (d1/peaks). Not Codex code.
# peaks.py OP POLICY THREADS FILE BIN... : max of 3 runs (binaries alternated) of ru_maxrss and peak footprint, MiB.
# OP c: encode FILE; OP d: each BIN encodes FILE once, then decodes its own frame.
import subprocess, sys, os
op, pol, thr, f = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
bins = sys.argv[5:]
tmp = "/private/tmp/claude-501/s/022577916842/scratchpad/r7/peaks"; os.makedirs(tmp, exist_ok=True)
env = dict(os.environ, KW_POLICY=pol, KW_THREADS=thr)
def timed(args):
    r = subprocess.run(["/usr/bin/time", "-l"] + args, env=env, capture_output=True, text=True)
    assert r.returncode == 0, r.stderr
    v = {}
    for line in r.stderr.splitlines():
        p = line.split()
        if len(p) >= 2 and p[0].isdigit(): v[" ".join(p[1:])] = int(p[0])
    return v["maximum resident set size"], v["peak memory footprint"]
# OP d: each binary decodes the frame IT wrote (frames differ for lite on 32-64 MiB inputs since lane T)
frames = {b: tmp + "/f%d.kw" % i for i, b in enumerate(bins)}
if op == "d":
    for b in bins: subprocess.run([b, "c", f, frames[b]], env=env, check=True)
res = {b: [0, 0] for b in bins}
for r in range(3):
    for b in (bins if r % 2 == 0 else bins[::-1]):
        m = timed([b, "c", f, tmp + "/x"]) if op == "c" else timed([b, "d", frames[b], tmp + "/x"])
        res[b] = [max(res[b][0], m[0]), max(res[b][1], m[1])]
print("%s %-28s pol=%s T=%s  " % (op, os.path.basename(f)[:28], pol, thr) +
      "  ".join("%s rss %.2f fp %.2f" % (os.path.basename(b), res[b][0] / 2**20, res[b][1] / 2**20) for b in bins), flush=True)
for x in list(frames.values()) + [tmp + "/x"]:
    if os.path.exists(x): os.remove(x)
