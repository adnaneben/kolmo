#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. The stacking tables of the round-6 integration, after
# probes-r5/stack.py. Development rows, not timing.
#   python3 -I stack_r6.py 1T ROWS1.tsv [ROWS2.tsv ...]   bench.py sessions (probes-r6/stack_chain.sh). Per preset (lite,
#       mix, fast) and stage (base p4j-rf, P0, +M1, +E1 (= +D2), +D1, +G2 = p4j-r6), totals over the 30 files: bytes,
#       encode / decode cycles per input byte (each session's sum, then the mean of the sessions), instructions per
#       byte, largest peak footprint; change against the base and against the previous stage, per session and pooled;
#       the A/A arm; lane D1's own build (D1 alone; D2 alone is p4j-r6p0's machine code); codec 18 (F1).
#   python3 -I stack_r6.py 4T PEAKS_A.tsv [PEAKS_B.tsv]   probes-e1/pw_e1.py sessions: sums of the per-file median walls
#       (encode, decode), the largest ru_maxrss per side, per preset and stage; the A/A arm; codec 18.
import sys, collections
MODE, FILES = sys.argv[1], sys.argv[2:]
PRE = ("lite", "mix", "fast")
def pc(a, b): return "%+.2f%%" % ((a / b - 1) * 100) if b else "-"

if MODE == "1T":
    COLS = "family kind file codec in out rt e_instr e_cyc e_mem e_cpu e_wall d_instr d_cyc d_mem d_cpu d_wall".split()
    S = []
    for fn in FILES:
        R = collections.defaultdict(dict)
        for l in list(open(fn))[1:]:
            r = dict(zip(COLS, l.rstrip("\n").split("\t"))); R[r["codec"]][r["file"]] = r
        S.append(R)
    def tot(R, name, skip=()):
        rs = [r for f, r in R[name].items() if not any(s in f for s in skip)]
        assert rs and all(r["rt"] == "ok" for r in rs), name
        g = lambda k: sum(int(r[k]) for r in rs)
        return dict(n=len(rs), i=g("in"), z=g("out"), ec=g("e_cyc"), dc=g("d_cyc"), ei=g("e_instr"), di=g("d_instr"),
                    em=max(int(r["e_mem"]) for r in rs) / 2**20, dm=max(int(r["d_mem"]) for r in rs) / 2**20)
    def pooled(name, skip=()):
        ts = [tot(R, name, skip) for R in S]
        t = dict(ts[0]); t["ec"] = sum(x["ec"] for x in ts) / len(ts); t["dc"] = sum(x["dc"] for x in ts) / len(ts)
        t["ei"] = sum(x["ei"] for x in ts) / len(ts); t["di"] = sum(x["di"] for x in ts) / len(ts)
        t["em"] = max(x["em"] for x in ts); t["dm"] = max(x["dm"] for x in ts); t["per"] = ts
        assert all(x["z"] == t["z"] for x in ts), name
        return t
    STEPS = [("base p4j-rf", "p4j-rf-%s"), ("P0 (p4j-r6p0)", "p4j-r6p0-%s"), ("+M1", "p4j-r6-s1-%s"),
             ("+E1 (= +D2)", "p4j-r6-s2-%s"), ("+D1", "p4j-r6-s4-%s"), ("+G2 = p4j-r6", "p4j-r6-%s")]
    print("Sessions: %d. c/B = cycles per input byte (each session's 30-file sum; mean of the sessions)." % len(S))
    print()
    print("| preset | stage | out bytes | enc c/B | dec c/B | enc vs base | dec vs base | enc step | dec step | enc step per session | dec step per session | enc instr/B | dec instr/B | peak fp enc / dec MiB |")
    print("|---|---|---:|---:|---:|---:|---:|---:|---:|---|---|---:|---:|---|")
    for p in PRE:
        base = prev = None
        for lab, fmt in STEPS:
            t = pooled(fmt % p)
            if base is None: base = prev = t
            ps = lambda k: " / ".join(pc(a[k], b[k]) for a, b in zip(t["per"], prev["per"]))
            print("| %s | %s | %s | %.2f | %.2f | %s | %s | %s | %s | %s | %s | %.1f | %.1f | %.1f / %.1f |" % (
                p, lab, format(t["z"], ","), t["ec"] / t["i"], t["dc"] / t["i"], pc(t["ec"], base["ec"]),
                pc(t["dc"], base["dc"]), pc(t["ec"], prev["ec"]), pc(t["dc"], prev["dc"]), ps("ec"), ps("dc"),
                t["ei"] / t["i"], t["di"] / t["i"], t["em"], t["dm"]))
            prev = t
    print()
    print("A/A (p4j-r6p0 twice) and the lanes' own builds against P0, pooled (per session):")
    for p in PRE:
        b0 = pooled("p4j-r6p0-%s" % p)
        for n in ("p4j-r6p0-%s-aa-r6" % p, "p4j-d1-%s" % p):
            t = pooled(n)
            print("  %-22s enc %s (%s), dec %s (%s); instr enc %s dec %s" % (
                n, pc(t["ec"], b0["ec"]), " / ".join(pc(a["ec"], c["ec"]) for a, c in zip(t["per"], b0["per"])),
                pc(t["dc"], b0["dc"]), " / ".join(pc(a["dc"], c["dc"]) for a, c in zip(t["per"], b0["per"])),
                pc(t["ei"], b0["ei"]), pc(t["di"], b0["di"])))
    print()
    print("D1/D2 decode stacking (1T, c/B; D2 alone = P0's machine code, both = D1 alone's decoder):")
    for p in PRE:
        b0, d1, s2, s4 = (pooled(n % p) for n in ("p4j-r6p0-%s", "p4j-d1-%s", "p4j-r6-s2-%s", "p4j-r6-s4-%s"))
        print("  %s: P0 = D2 alone %.2f | D1 alone %.2f (%s) | integrated before D1 %.2f -> with D1 %.2f (%s)" % (
            p, b0["dc"] / b0["i"], d1["dc"] / d1["i"], pc(d1["dc"], b0["dc"]), s2["dc"] / s2["i"],
            s4["dc"] / s4["i"], pc(s4["dc"], s2["dc"])))
    print()
    for skip, lab in (((), "30 files"), (("corpus-grp3.bzip2.zip",), "29 files")):
        if "c18" not in S[0]: break
        c = pooled("c18", skip)
        for n in ("p4j-rf-fast", "p4j-r6-fast", "p4j-r6-mix", "p4j-r6-lite"):
            t = pooled(n, skip)
            print("F1 %s: %-12s enc %.2f dec %.2f c/B bytes %s | c18 enc %.2f dec %.2f bytes %s | enc %s dec %s vs c18" % (
                lab, n, t["ec"] / t["i"], t["dc"] / t["i"], format(t["z"], ","), c["ec"] / c["i"], c["dc"] / c["i"],
                format(c["z"], ","), pc(t["ec"], c["ec"]), pc(t["dc"], c["dc"])))
else:
    S = []
    for fn in FILES:
        ls = list(open(fn)); h = ls[0].rstrip("\n").split("\t")
        R = collections.defaultdict(dict)
        for l in ls[1:]:
            r = dict(zip(h, l.rstrip("\n").split("\t"))); R[r["codec"]][r["file"]] = r
        S.append(R)
    def tot(R, name, skip=()):
        rs = [r for f, r in R[name].items() if not any(s in f for s in skip)]
        return dict(n=len(rs), z=sum(int(r["out"]) for r in rs), e=sum(float(r["e_med"]) for r in rs),
                    d=sum(float(r["d_med"]) for r in rs) if rs and rs[0]["d_med"] else 0.0,
                    er=max(int(r["e_rss"]) for r in rs) / 2**20,
                    dr=max(int(r["d_rss"]) for r in rs) / 2**20 if rs[0]["d_rss"] else 0.0)
    STEPS = [("base p4j-rf", "p4j-rf-%s"), ("P0 (p4j-r6p0)", "p4j-r6p0-%s"), ("+M1", "p4j-r6s1-%s"),
             ("+E1 (= +D2)", "p4j-r6s2-%s"), ("+D1", "p4j-r6s4-%s"), ("+G2 = p4j-r6", "p4j-r6-%s")]
    print("4T walls: sum over the files of the per-file median of 5 (s), each session; max ru_maxrss MiB over files and sessions.")
    print()
    print("| preset | stage | enc s (per session) | dec s (per session) | enc vs base | dec vs base | enc step | dec step | max RSS enc / dec MiB |")
    print("|---|---|---|---|---:|---:|---:|---:|---|")
    for p in PRE:
        base = prev = None
        for lab, fmt in STEPS:
            ts = [tot(R, fmt % p) for R in S]
            e = sum(t["e"] for t in ts) / len(ts); d = sum(t["d"] for t in ts) / len(ts)
            cur = dict(e=e, d=d)
            if base is None: base = prev = cur
            print("| %s | %s | %.2f (%s) | %.2f (%s) | %s | %s | %s | %s | %.1f / %.1f |" % (
                p, lab, e, " / ".join("%.2f" % t["e"] for t in ts), d, " / ".join("%.2f" % t["d"] for t in ts),
                pc(e, base["e"]), pc(d, base["d"]), pc(e, prev["e"]), pc(d, prev["d"]),
                max(t["er"] for t in ts), max(t["dr"] for t in ts)))
            prev = cur
    print()
    for R in S:
        a, b = tot(R, "p4j-r6p0-fast"), tot(R, "p4j-r6p0-fast-aa")
        c = tot(R, "c18")
        print("session: A/A fast enc %s dec %s; c18 enc %.2f s dec %.2f s, max RSS %.1f / %.1f MiB" % (
            pc(b["e"], a["e"]), pc(b["d"], a["d"]), c["e"], c["d"], c["er"], c["dr"]))
