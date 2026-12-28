#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, analysis only. The spread of the bytes-at-stake estimate over probe placements:
# runs feat2 with SEEDX = 0..N-1 on the named tuning inputs and prints min / mean / max of the estimate and of the
# R3 bin coverages. Shows how far an input near the threshold can move with the probe positions.
#   python3 -I seeds2.py ORACLE.tsv TUNE.lst FEAT2 N NAME...
import sys, os, subprocess, tempfile
HERE = os.path.dirname(os.path.abspath(__file__))
sys.argv, rest = sys.argv[:3], sys.argv[3:]
FEAT, N, names = rest[0], int(rest[1]), rest[2:]
sys.argv = [sys.argv[0], sys.argv[1], "/nonexistent"]
exec(open(os.path.join(HERE, "decide2.py")).read().split('if __name__ == "__main__":')[0])
lst = dict(l.rstrip("\n").split("\t") for l in open(sys.argv[1].replace("oracle-tune.tsv", "oracle-tune.tsv")) if False)
paths = dict(l.rstrip("\n").split("\t") for l in open(os.environ["TUNELST"]))
for nm in names:
    es, b8s = [], []
    for s in range(N):
        with tempfile.NamedTemporaryFile("w+", delete=False) as tf:
            subprocess.run([FEAT, paths[nm]], stdout=tf, env=dict(os.environ, SEEDX=str(s * 7919 + 1)), check=True)
        pr = []
        for l in open(tf.name):
            if l.startswith("#"): continue
            v = list(map(int, l.split())); pr.append((v[0], v[1], v[2] / 100.0, v[3::2], v[4::2]))
        os.remove(tf.name)
        e, cv = feats(pr); es.append(e); b8s.append(cv[8])
    print("%-36s est min %.2f%% mean %.2f%% max %.2f%% (T %.2f%%)  b8 %.3f-%.3f" % (
        nm, 100 * min(es), 100 * sum(es) / N, 100 * max(es), 100 * T, min(b8s), max(b8s)))
