#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, not Codex code. Summary of rfdiff.py's TSV: the required checks, then one
# table row per lite case of 32-64 MiB (input, threads): bytes, encode / decode instructions (millions), encoder /
# decoder max RSS (MB) for p4j-sf, p4j-r5 and p4j-rf, the guard's decision, and the target verdict for p4j-rf:
#   ok     bytes <= sf x 1.01, encode and decode instructions <= sf x 1.05, both peaks <= sf's;
#   r5     not ok, but the frame is p4j-r5's and p4j-r5 is smaller than p4j-sf (the task's exception);
#   ok~    ok but for a peak above p4j-sf's by at most 1 MB (max RSS of one run moves by that much between runs);
#   both   not ok, but all three frames are equal (lane L splits too): the difference is p4j-r5's, not the guard's;
#   MISS   none of these.
#   python3 -I rfsum.py RFDIFF.tsv [--table]
import sys
M = 1 << 20
rows = [l.rstrip("\n").split("\t") for l in open(sys.argv[1]) if l.strip()]
table = "--table" in sys.argv
inputs = {r[0] for r in rows}
bad = []
for r in rows:
    inr = 32 * M < int(r[1]) <= 64 * M
    if r[9] != "ok" or r[10] != "ok" or "FAIL" in r[11] or r[12] == "OTHER" or \
       ((r[4] != "same" or r[5] != "same") and not (r[2] == "8" and inr)):
        bad.append(r[:13])
lite = [r for r in rows if r[2] == "8" and 32 * M < int(r[1]) <= 64 * M]
non = [r for r in rows if not (r[2] == "8" and 32 * M < int(r[1]) <= 64 * M)]
print("inputs %d, cases %d; failures of the required checks: %d" % (len(inputs), len(rows), len(bad)))
for b in bad[:20]: print("  BAD", b)
print("cases other than lite 32-64 MiB: %d, identical to p4j-r5 %d, to p4j-sf %d" % (
    len(non), sum(r[5] == "same" for r in non), sum(r[4] == "same" for r in non)))
diff_sf = [r for r in rows if r[4] == "DIFF"]
print("frames differing from p4j-sf's: %d, decoded exactly by p4j-sf and p4j-r4g: %d" % (
    len(diff_sf), sum(r[11] == "sf=ok,r4g=ok" for r in diff_sf)))
print("decodes: every NEW frame at 1, 2, 4, 8, 16 threads exact: %s; frames thread-independent: %s" % (
    all(r[9] == "ok" for r in rows), all(r[10] == "ok" for r in rows)))
cnt = {}
verd = {}
out = []
for r in lite:
    g = r[12]; t = r[3]
    m = [int(x) for x in r[13:25]]
    sf, r5, nw = m[0:4], m[4:8], m[8:12]
    zs, zr, zn = int(r[6]), int(r[7]), int(r[8])
    core = zn <= zs * 1.01 and nw[0] <= sf[0] * 1.05 and nw[1] <= sf[1] * 1.05
    ok = core and nw[2] <= sf[2] and nw[3] <= sf[3]
    near = core and nw[2] <= sf[2] + 1000000 and nw[3] <= sf[3] + 1000000
    v = "ok" if ok else ("ok~" if near else ("r5" if r[5] == "same" and zr < zs else
        ("both" if g == "both" else "MISS")))
    cnt[(t, g)] = cnt.get((t, g), 0) + 1
    verd[(t, v)] = verd.get((t, v), 0) + 1
    pc = lambda a, b: 100.0 * (a - b) / b if b > 0 else 0.0
    out.append("| %s | %s | %s | %s | %d / %d / %d | %+.2f%% | %.0f / %.0f / %.0f | %.0f / %.0f / %.0f | %.1f / %.1f / %.1f | %.1f / %.1f / %.1f | %s |" % (
        r[0], t, g, "%+.2f%%" % pc(zn, zs), zs, zr, zn, pc(zn, zr), sf[0] / 1e6, r5[0] / 1e6, nw[0] / 1e6,
        sf[1] / 1e6, r5[1] / 1e6, nw[1] / 1e6, sf[2] / 1e6, r5[2] / 1e6, nw[2] / 1e6, sf[3] / 1e6, r5[3] / 1e6,
        nw[3] / 1e6, v))
for t in ("1", "4"):
    print("lite 32-64 MiB, %s thread(s): %d cases; guard keep %d, split %d, both %d; verdict ok %d, ok~ %d, r5 %d, both %d, MISS %d" % (
        t, sum(v for (tt, g), v in cnt.items() if tt == t), cnt.get((t, "keep"), 0), cnt.get((t, "split"), 0),
        cnt.get((t, "both"), 0), verd.get((t, "ok"), 0), verd.get((t, "ok~"), 0), verd.get((t, "r5"), 0),
        verd.get((t, "both"), 0), verd.get((t, "MISS"), 0)))
    zs = sum(int(r[6]) for r in lite if r[3] == t); zr = sum(int(r[7]) for r in lite if r[3] == t)
    zn = sum(int(r[8]) for r in lite if r[3] == t)
    print("  bytes total sf %d, r5 %d (%+.2f%%), rf %d (%+.2f%% vs sf, %+.2f%% vs r5)" % (
        zs, zr, 100.0 * (zr - zs) / zs, zn, 100.0 * (zn - zs) / zs, 100.0 * (zn - zr) / zr))
for l in out:
    if l.endswith("MISS |") or l.endswith("both |"): print(l)
if table:
    print("| input | T | guard | rf vs sf | bytes sf / r5 / rf | rf vs r5 | enc Minstr sf / r5 / rf | dec Minstr | enc peak MB | dec peak MB | verdict |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    for l in out: print(l)
