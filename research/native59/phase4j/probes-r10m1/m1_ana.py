#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code (probes-sc/sc_ana.py for lane M1). Tables of lane M1's two 1T
# bench.py sessions (quiet_m1.sh bench): per preset (lite, fast), p4j-r10 against p4j-r10m1, encode and decode cycles
# per input byte (sum of cycles / sum of input bytes), per session and the mean of the two, on 30 and 29 files (29 =
# without corpus-grp3.bzip2.zip, decision 7); instructions per byte; bytes equal; the A/A arms (p4j-r10-aa against
# p4j-r10); the change beyond A/A; the maximum of bench.py's e_mem / d_mem per arm (MiB) and per-file memory changes.
#   python3 -I m1_ana.py ROWS1.tsv ROWS2.tsv
import sys, csv
ZIP = "corpus-grp3.bzip2.zip"


def load(p):
    d = {}
    for r in csv.DictReader(open(p), delimiter="\t"):
        if r["rt"] != "ok": print("NOT OK", r["codec"], r["file"])
        d[(r["codec"], r["file"])] = r
    return d


def per_byte(d, codec, key, skipzip=False):
    v = n = 0
    for (c, f), r in d.items():
        if c != codec or (skipzip and f.endswith(ZIP)): continue
        v += float(r[key]); n += int(r["in"])
    return v / n if n else float("nan")


def outb(d, codec, skipzip=False):
    return sum(int(r["out"]) for (c, f), r in d.items() if c == codec and not (skipzip and f.endswith(ZIP)))


def files(d, codec):
    return sorted(f for (c, f) in d if c == codec)


S = [load(p) for p in sys.argv[1:3]]
pc = lambda a, b: (a / b - 1) * 100
print("## p4j-r10 -> p4j-r10m1, 1T, cycles per byte (session 1 / session 2; mean of the two changes)\n")
print("| preset | files | bytes equal | enc r10 | enc m1 | enc change | A/A enc | dec r10 | dec m1 | dec change | A/A dec | instr enc / dec i/B |")
print("|---|---|---|---:|---:|---|---|---:|---:|---|---|---|")
for p in ("lite", "fast"):
    a, m, aa = "p4j-r10-" + p, "p4j-r10m1-" + p, "p4j-r10-aa-" + p
    for z, nm in ((False, "30"), (True, "29")):
        eq = all(outb(s, a, z) == outb(s, m, z) == outb(s, aa, z) for s in S)
        nfiles = [len([f for f in files(s, m) if not (z and f.endswith(ZIP))]) for s in S]
        cells = []
        for k in ("e_cyc", "d_cyc"):
            b = [per_byte(s, a, k, z) for s in S]; n = [per_byte(s, m, k, z) for s in S]; q = [per_byte(s, aa, k, z) for s in S]
            ch = [pc(n[i], b[i]) for i in range(2)]; ca = [pc(q[i], b[i]) for i in range(2)]
            cells += ["%.2f" % (sum(b) / 2), "%.2f" % (sum(n) / 2), "**%+.2f%%** (%+.2f / %+.2f)" % (sum(ch) / 2, ch[0], ch[1]),
                      "%+.2f%% (%+.2f / %+.2f)" % (sum(ca) / 2, ca[0], ca[1])]
        ins = []
        for k in ("e_instr", "d_instr"):
            b = [per_byte(s, a, k, z) for s in S]; n = [per_byte(s, m, k, z) for s in S]
            ins.append("%+.4f" % ((sum(n) - sum(b)) / 2))
        print("| %s | %s (%d/%d) | %s | %s | %s |" % (p, nm, nfiles[0], nfiles[1], "yes" if eq else "NO", " | ".join(cells), " / ".join(ins)))
print("\n## Peaks in bench.py (ru_maxrss of the median run; MiB): maximum over the 30 files, max of the two sessions\n")
for c in ("p4j-r10-lite", "p4j-r10m1-lite", "p4j-r10-aa-lite", "p4j-r10-fast", "p4j-r10m1-fast", "p4j-r10-aa-fast"):
    print("- %s: enc %.2f, dec %.2f" % (c, max(max(int(r["e_mem"]) for (cc, f), r in s.items() if cc == c) for s in S) / 2**20,
                                         max(max(int(r["d_mem"]) for (cc, f), r in s.items() if cc == c) for s in S) / 2**20))
print("\n## Per file (session 1 / session 2), fast: cycles change r10 -> m1 (enc, dec) and A/A, Mc\n")
for f in files(S[0], "p4j-r10m1-fast"):
    row = []
    for s in S:
        r, m, q = s[("p4j-r10-fast", f)], s[("p4j-r10m1-fast", f)], s[("p4j-r10-aa-fast", f)]
        row.append("enc %+.1f (aa %+.1f) dec %+.1f (aa %+.1f)" % ((float(m["e_cyc"]) - float(r["e_cyc"])) / 1e6, (float(q["e_cyc"]) - float(r["e_cyc"])) / 1e6,
                                                               (float(m["d_cyc"]) - float(r["d_cyc"])) / 1e6, (float(q["d_cyc"]) - float(r["d_cyc"])) / 1e6))
    print("- %s: %s" % (f.rsplit("/", 1)[-1][:40], " | ".join(row)))
