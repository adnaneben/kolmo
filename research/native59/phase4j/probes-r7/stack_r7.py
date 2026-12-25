#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code (probes-r6/stack_r6.py for round 7). The stacking tables of
# the round-7 integration. Development rows, not timing.
#   python3 -I stack_r7.py 1T ROWS1.tsv [ROWS2.tsv ...]   bench.py sessions (probes-r7/stack_chain.sh). Per preset (lite,
#       mix, fast) and stage (base p4j-r6fix, +EP (= base), +GT, +DW, +DA (= +DW), +DR, +EN = p4j-r7), totals over the
#       30 files: bytes, encode / decode cycles per input byte (each session's sum, then the mean of the sessions),
#       instructions per byte, largest peak footprint; change against the base and the previous stage, per session and
#       pooled. Then section 5 step 5's decoder table (1T decode: base, DA alone, DR alone, DW alone, DA + DR, all
#       three), the A/A arm, codec 18 (F1, 30 and 29 files).
#   python3 -I stack_r7.py 4T PEAKS_A.tsv [PEAKS_B.tsv]   probes-r7/pw_r7.py sessions: sums of the per-file median walls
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
    STEPS = [("base p4j-r6fix (= +EP)", "p4j-r6fix-%s"), ("+GT", "p4j-r7-s1-%s"), ("+DW (= +DA)", "p4j-r7-s2-%s"),
             ("+DR", "p4j-r7-s3-%s"), ("+EN = p4j-r7", "p4j-r7-%s")]
    print("Sessions: %d. c/B = cycles per input byte (each session's 30-file sum; mean of the sessions)." % len(S))
    print("+EP and +DA add no code (step-0 NO-GO, not merged): their rows equal the row above them.")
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
    print("A/A (p4j-r6fix twice) against the base, pooled (per session):")
    for p in PRE:
        b0 = pooled("p4j-r6fix-%s" % p); t = pooled("p4j-r6fix-aa-%s" % p)
        print("  %-20s enc %s (%s), dec %s (%s)" % ("p4j-r6fix-aa-" + p, pc(t["ec"], b0["ec"]),
              " / ".join(pc(a["ec"], c["ec"]) for a, c in zip(t["per"], b0["per"])), pc(t["dc"], b0["dc"]),
              " / ".join(pc(a["dc"], c["dc"]) for a, c in zip(t["per"], b0["per"]))))
    print()
    print("Decoder stacking (plan/ROUND7.md section 5 step 5), 1T decode c/B, pooled; per session in brackets; change against the base:")
    print()
    print("| preset | base (= DA alone) | DR alone (p4j-dr) | DW alone (p4j-dw) | DA + DR (= DR alone) | all three (p4j-r7-dwdr) | in the integration: +DW, +DR (s2, s3) | A/A |")
    print("|---|---|---|---|---|---|---|---|")
    for p in PRE:
        b0 = pooled("p4j-r6fix-%s" % p)
        cell = lambda t: "%.2f (%s) %s" % (t["dc"] / t["i"], " / ".join(pc(a["dc"], c["dc"]) for a, c in zip(t["per"], b0["per"])), pc(t["dc"], b0["dc"]))
        dr, dw, dd, s2, s3, aa = (pooled(n % p) for n in ("p4j-dr-%s", "p4j-dw-%s", "p4j-r7-dwdr-%s", "p4j-r7-s2-%s", "p4j-r7-s3-%s", "p4j-r6fix-aa-%s"))
        print("| %s | %.2f | %s | %s | %s | %s | %s ; %s | %s |" % (p, b0["dc"] / b0["i"], cell(dr), cell(dw), cell(dr), cell(dd),
              cell(s2), cell(s3), cell(aa)))
    print()
    print("Best single decoder lane against the stack (all three = DW + DR), per preset:")
    for p in PRE:
        dr, dw, dd = (pooled(n % p) for n in ("p4j-dr-%s", "p4j-dw-%s", "p4j-r7-dwdr-%s"))
        best = min((dr, "DR"), (dw, "DW"), key=lambda x: x[0]["dc"])
        print("  %s: best single %s %.2f c/B; stack %.2f c/B: stack vs best %s (keep rule: worse by 0.3%% or more -> best subset)" % (
            p, best[1], best[0]["dc"] / best[0]["i"], dd["dc"] / dd["i"], pc(dd["dc"], best[0]["dc"])))
    print()
    for skip, lab in (((), "30 files"), (("corpus-grp3.bzip2.zip",), "29 files")):
        if "c18" not in S[0]: break
        c = pooled("c18", skip)
        for n in ("p4j-r6fix-fast", "p4j-r7-fast", "p4j-r7-mix", "p4j-r7-lite"):
            t = pooled(n, skip)
            print("F1 %s: %-15s enc %.2f dec %.2f c/B bytes %s | c18 enc %.2f dec %.2f bytes %s | enc %s dec %s vs c18 (per session dec %s)" % (
                lab, n, t["ec"] / t["i"], t["dc"] / t["i"], format(t["z"], ","), c["ec"] / c["i"], c["dc"] / c["i"],
                format(c["z"], ","), pc(t["ec"], c["ec"]), pc(t["dc"], c["dc"]),
                " / ".join(pc(a["dc"], b["dc"]) for a, b in zip(t["per"], c["per"]))))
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
    STEPS = [("base p4j-r6fix (= +EP)", "p4j-r6fix-%s"), ("+GT", "p4j-r7s1-%s"), ("+DW (= +DA)", "p4j-r7s2-%s"),
             ("+DR", "p4j-r7s3-%s"), ("+EN = p4j-r7", "p4j-r7-%s")]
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
    for k, R in enumerate(S):
        c = tot(R, "c18")
        aa = "; ".join("A/A %s enc %s dec %s" % (p, pc(tot(R, "p4j-r6fix-aa-" + p)["e"], tot(R, "p4j-r6fix-" + p)["e"]),
                       pc(tot(R, "p4j-r6fix-aa-" + p)["d"], tot(R, "p4j-r6fix-" + p)["d"])) for p in PRE)
        f = tot(R, "p4j-r7-fast")
        print("session %d: %s; c18 enc %.2f s dec %.2f s, max RSS %.1f / %.1f MiB; p4j-r7-fast vs c18 enc %s dec %s" % (
            k + 1, aa, c["e"], c["d"], c["er"], c["dr"], pc(f["e"], c["e"]), pc(f["d"], c["d"])))
