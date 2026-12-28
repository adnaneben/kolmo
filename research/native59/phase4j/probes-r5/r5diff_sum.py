#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code. Summary of r5diff.py's rows: case counts, the checks that
# must hold (every frame equal to lane T's; policies 7 and 9-12 equal to p4j-sf; lite equal to p4j-sf outside 32-64
# MiB; every decode exact; frames independent of the thread count; changed frames read by p4j-sf and p4j-r4g), and
# the changed lite frames by group with their bytes (p4j-sf -> integrated build, at the first thread count).
#   python3 -I r5diff_sum.py R5DIFF.tsv
import sys, collections
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1]) if l.strip()]
bad = []
n_diff = 0
grp = collections.defaultdict(lambda: [0, 0, 0])
inputs = set()
for r in rows:
    name, n, p, t, vs_sf, vs_t, zs, zn, dec, thr, old = r[0], int(r[1]), int(r[2]), int(r[3]), r[4], r[5], int(r[6]), int(r[7]), r[8], r[9], r[10]
    inputs.add(name)
    if vs_t != "same": bad.append(("not equal to lane T's frame", r))
    if dec != "ok": bad.append(("decode", r))
    if thr != "ok": bad.append(("thread-dependent", r))
    if vs_sf != "same":
        n_diff += 1
        if p != 8 or not (32 << 20) < n <= (64 << 20): bad.append(("changed outside lite 32-64 MiB", r))
        if old != "sf=ok,r4g=ok": bad.append(("old decoders", r))
        if t == 1:
            g = name.split(":")[0]; grp[g][0] += 1; grp[g][1] += zs; grp[g][2] += zn
print("inputs %d, cases %d, identical to p4j-sf %d, changed %d (all policy 8, 32-64 MiB: %s)" % (
    len(inputs), len(rows), len(rows) - n_diff, n_diff, "yes" if not any(b[0].startswith("changed") for b in bad) else "NO"))
print("every frame byte-identical to lane T's (bench/bin/p4j-t): %s" % ("yes" if not any(b[0].startswith("not equal") for b in bad) else "NO"))
print("every decode exact; frames thread-independent; changed frames read by p4j-sf and p4j-r4g: %s" % (
    "yes" if not any(b[0] in ("decode", "thread-dependent", "old decoders") for b in bad) else "NO"))
print("changed lite frames at the first thread count, by group: frames, bytes p4j-sf -> new")
for g, (k, a, b) in sorted(grp.items()):
    print("  %-8s %3d  %13d -> %13d (%+.2f%%)" % (g, k, a, b, (b / a - 1) * 100))
for b in bad[:20]: print("FAIL", b[0], "\t".join(b[1]))
sys.exit(1 if bad else 0)
