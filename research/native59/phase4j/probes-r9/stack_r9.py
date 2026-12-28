#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code (after probes-r8/stack_r8.py). The stacking tables of the
# round-9 integration (ROUND9.md section 5) and the 30- and 29-file tables for F1, F2 and F4 against section 1's bars.
# Development rows, not timing. BW, IK and IP changed no codec file: +BW = +IK = +BW+IK = the base (p4j-r8); p4j-bw is
# BW's own build (text identical to p4j-r8) and is shown as "BW" and "BW+IK" at 4T; IK has no binary.
#   python3 -I stack_r9.py 1T ROWS1.tsv [ROWS2.tsv ...]   bench.py sessions (probes-r9/stack_chain.sh 1T). c/B = cycles
#       per input byte: each session's sum over the files, then the mean of the sessions; per-session changes in
#       brackets. Tables: the 1T decode stack (base, HW alone, integrated) and the 1T encode table for IK (base = IK,
#       integrated), lite, mix and fast, with the A/A arm (p4j-r8-aa); lane HW's file groups (webster, 12 fused-path
#       files, 17 column-path files); F1 (fast vs c18), F4 (lite vs bsc) and mix vs c18 on 30 and 29 files.
#   python3 -I stack_r9.py 4T PEAKS_A.tsv [PEAKS_B.tsv]   probes-r9/pw_r9.py sessions: sums of the per-file median walls,
#       the largest ru_maxrss per side; the 4T encode stack (base = IK, BW = BW+IK, HW, integrated); A/A; F2.
import sys, collections
MODE, FILES = sys.argv[1], sys.argv[2:]
PRE = ("lite", "mix", "fast")
ZIP = "corpus-grp3.bzip2.zip"
# lane DC's / HW's 12 fused-path files (probes-hw/hwsum.py); the other 17 of the 29 take the column path at fast
FUSED = {"webster", "akiyo_cif.y4m", "owid_co2.db", "SRR835775.fastq", "users_noindex_16k.db", "tar__canterbury",
         "genomics__srr835775", "loghub_all.log", "ooffice", "exe__ooffice-x86", "sys_69071005_AppleGothic.ttf.ttf",
         "owid_co2.uncompressed.feather"}
def base(f): return f.rsplit("/", 1)[-1]
SETS = [("30 files", lambda f: True), ("29 files (no zip)", lambda f: base(f) != ZIP),
        ("webster", lambda f: base(f) == "webster"), ("12 fused-path files", lambda f: base(f) in FUSED),
        ("17 column-path files", lambda f: base(f) not in FUSED and base(f) != ZIP)]
def pc(a, b): return "%+.2f%%" % ((a / b - 1) * 100) if b else "-"
def verdict(n, r): return "won" if n <= 0.994 * r else ("tie" if n <= 1.006 * r else "lost")

if MODE == "1T":
    COLS = "family kind file codec in out rt e_instr e_cyc e_mem e_cpu e_wall d_instr d_cyc d_mem d_cpu d_wall".split()
    S = []
    for fn in FILES:
        R = collections.defaultdict(dict)
        for l in list(open(fn))[1:]:
            r = dict(zip(COLS, l.rstrip("\n").split("\t"))); R[r["codec"]][r["file"]] = r
        S.append(R)
    def tot(R, name, sel=lambda f: True):
        rs = [r for f, r in R[name].items() if sel(f)]
        assert rs and all(r["rt"] == "ok" for r in rs), name
        g = lambda k: sum(int(r[k]) for r in rs)
        return dict(n=len(rs), i=g("in"), z=g("out"), ec=g("e_cyc"), dc=g("d_cyc"), ei=g("e_instr"), di=g("d_instr"),
                    em=max(int(r["e_mem"]) for r in rs) / 2**20, dm=max(int(r["d_mem"]) for r in rs) / 2**20)
    def pooled(name, sel=lambda f: True):
        ts = [tot(R, name, sel) for R in S]
        t = dict(ts[0])
        for k in ("ec", "dc", "ei", "di"): t[k] = sum(x[k] for x in ts) / len(ts)
        t["em"] = max(x["em"] for x in ts); t["dm"] = max(x["dm"] for x in ts); t["per"] = ts
        assert all(x["z"] == t["z"] and x["n"] == t["n"] for x in ts), name
        return t
    def cb(t, k): return t[k] / t["i"]
    def per(t, b, k): return " / ".join(pc(x[k], y[k]) for x, y in zip(t["per"], b["per"]))
    print("Sessions: %d. c/B = cycles per input byte (each session's sum; mean of the sessions); per-session changes in brackets." % len(S))
    print("BW, IK and IP changed no codec file: +BW = +IK = the base p4j-r8. HW alone = p4j-hw; integrated = p4j-r9.")
    print()
    print("### 1T decode stack (base, HW alone, integrated), decode c/B, 30 files")
    print()
    print("| preset | base p4j-r8 | HW alone p4j-hw | integrated p4j-r9 | A/A p4j-r8-aa | best single lane vs stack | rule (stack worse by >= 0.3%: keep the best subset) | out bytes base / r9 | dec i/B base / r9 | dec peak fp MiB base / r9 |")
    print("|---|---|---|---|---|---|---|---|---|---|")
    for p in PRE:
        b = pooled("p4j-r8-" + p); h = pooled("p4j-hw-" + p); n = pooled("p4j-r9-" + p); a = pooled("p4j-r8-aa-" + p)
        assert b["z"] == h["z"] == n["z"] == a["z"], (p, "bytes differ")
        d = (n["dc"] / h["dc"] - 1) * 100
        print("| %s | %.2f | %.2f %s (%s) | %.2f %s (%s) | %.2f %s (%s) | HW alone %.2f, stack %.2f: %+.2f%% | %s | %s / %s | %.1f / %.1f | %.1f / %.1f |" % (
            p, cb(b, "dc"), cb(h, "dc"), pc(h["dc"], b["dc"]), per(h, b, "dc"), cb(n, "dc"), pc(n["dc"], b["dc"]), per(n, b, "dc"),
            cb(a, "dc"), pc(a["dc"], b["dc"]), per(a, b, "dc"), cb(h, "dc"), cb(n, "dc"), d,
            "stack kept" if d < 0.3 else "STACK WORSE: keep the best subset", format(b["z"], ","), format(n["z"], ","),
            b["di"] / b["i"], n["di"] / n["i"], b["dm"], n["dm"]))
    print()
    print("### 1T encode table for IK (IK = base: no codec change), encode c/B, 30 files")
    print()
    print("| preset | base p4j-r8 (= +IK = +BW) | integrated p4j-r9 | HW alone p4j-hw | A/A p4j-r8-aa | enc i/B base / r9 | enc peak fp MiB base / r9 |")
    print("|---|---|---|---|---|---|---|")
    for p in PRE:
        b = pooled("p4j-r8-" + p); h = pooled("p4j-hw-" + p); n = pooled("p4j-r9-" + p); a = pooled("p4j-r8-aa-" + p)
        print("| %s | %.2f | %.2f %s (%s) | %.2f %s (%s) | %.2f %s (%s) | %.1f / %.1f | %.1f / %.1f |" % (
            p, cb(b, "ec"), cb(n, "ec"), pc(n["ec"], b["ec"]), per(n, b, "ec"), cb(h, "ec"), pc(h["ec"], b["ec"]), per(h, b, "ec"),
            cb(a, "ec"), pc(a["ec"], b["ec"]), per(a, b, "ec"), b["ei"] / b["i"], n["ei"] / n["i"], b["em"], n["em"]))
    print()
    print("### Fast 1T decode by lane HW's file groups (c/B; change vs base and vs c18, per session)")
    print()
    print("| set | base p4j-r8 | HW alone | integrated p4j-r9 | A/A | c18 | r9 vs base | r9 vs c18 | HW vs c18 |")
    print("|---|---:|---:|---:|---:|---:|---|---|---|")
    for lab, sel in SETS:
        b = pooled("p4j-r8-fast", sel); h = pooled("p4j-hw-fast", sel); n = pooled("p4j-r9-fast", sel)
        a = pooled("p4j-r8-aa-fast", sel); c = pooled("c18", sel)
        print("| %s | %.2f | %.2f | %.2f | %.2f | %.2f | %s (%s) | %s (%s) | %s (%s) |" % (lab, cb(b, "dc"), cb(h, "dc"), cb(n, "dc"), cb(a, "dc"), cb(c, "dc"),
              pc(n["dc"], b["dc"]), per(n, b, "dc"), pc(n["dc"], c["dc"]), per(n, c, "dc"), pc(h["dc"], c["dc"]), per(h, c, "dc")))
    print()
    print("### Rivals, one thread (same sessions): F1, F4, mix vs c18, against ROUND9.md section 1")
    print()
    # ROUND9.md section 1 development bars: F1-29 decode in-session 0.994 x c18 (121.11 at R8-measure's c18) and
    # fixed 120.84; F1-29 encode in-session 0.994 x c18 (118.48) and fixed 118.33; F4 lite 1T encode 77.04.
    BARS = {("fast", "29 files (no zip)"): (118.33, 120.84), ("lite", "30 files"): (77.04, None)}
    print("| build | comparison | set | base enc / dec c/B | build enc / dec c/B | rival enc / dec c/B | in-session bar (0.994 x rival) enc / dec | build vs rival enc / dec (per session) | bytes build / rival | verdict | section 1 fixed dev bar enc / dec c/B |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    for bl, arm in (("integrated p4j-r9", "p4j-r9-"), ("HW alone p4j-hw", "p4j-hw-"), ("base p4j-r8", "p4j-r8-")):
      for lab, mine, rival in (("F1 fast vs c18", "fast", "c18"), ("F4 lite vs bsc", "lite", "bsc"), ("mix vs c18", "mix", "c18")):
        for st, sel in SETS[:2]:
            b = pooled("p4j-r8-" + mine, sel); n = pooled(arm + mine, sel); r = pooled(rival, sel)
            won = ["enc " + verdict(n["ec"], r["ec"]), "dec " + verdict(n["dc"], r["dc"]), "size " + ("won" if n["z"] < r["z"] else "lost")]
            bar = "-"
            if (mine, st) in BARS:
                be, bd = BARS[(mine, st)]
                bar = "%.2f: %s" % (be, "met" if cb(n, "ec") <= be else "not met (%+.2f)" % (cb(n, "ec") - be))
                if bd: bar += " / %.2f: %s" % (bd, "met" if cb(n, "dc") <= bd else "not met (%+.2f)" % (cb(n, "dc") - bd))
            print("| %s | %s | %s | %.2f / %.2f | %.2f / %.2f | %.2f / %.2f | %.2f / %.2f | %s / %s (%s; %s) | %s / %s | %s | %s |" % (
                bl, lab, st, cb(b, "ec"), cb(b, "dc"), cb(n, "ec"), cb(n, "dc"), cb(r, "ec"), cb(r, "dc"), 0.994 * cb(r, "ec"), 0.994 * cb(r, "dc"),
                pc(n["ec"], r["ec"]), pc(n["dc"], r["dc"]), per(n, r, "ec"), per(n, r, "dc"), format(n["z"], ","), format(r["z"], ","), ", ".join(won), bar))
    print()
    print("Peak footprint in these rows (bench.py, MiB, max over files and sessions), enc / dec: " + "; ".join(
        "%s %.1f / %.1f" % (a, pooled(a)["em"], pooled(a)["dm"]) for a in
        ("p4j-r8-lite", "p4j-r9-lite", "bsc", "p4j-r8-mix", "p4j-r9-mix", "p4j-r8-fast", "p4j-r9-fast", "c18")))
    print()
    print("Per-file webster (fast), r9 vs base enc / dec cycles per session:",
          "; ".join("%s / %s" % (pc(int(R["p4j-r9-fast"][f]["e_cyc"]), int(R["p4j-r8-fast"][f]["e_cyc"])), pc(int(R["p4j-r9-fast"][f]["d_cyc"]), int(R["p4j-r8-fast"][f]["d_cyc"])))
                    for R in S for f in R["p4j-r9-fast"] if base(f) == "webster"))

if MODE == "4T":
    S = []
    for fn in FILES:
        R = collections.defaultdict(dict)
        rows = [l.rstrip("\n").split("\t") for l in open(fn)]
        H = rows[0]
        for r in rows[1:]:
            d = dict(zip(H, r)); R[d["codec"]][d["file"]] = d
        S.append(R)
    def tot(R, name, sel=lambda f: True):
        rs = [r for f, r in R[name].items() if sel(f)]
        return dict(n=len(rs), e=sum(float(r["e_med"]) for r in rs), d=sum(float(r["d_med"]) for r in rs),
                    z=sum(int(r["out"]) for r in rs), er=max(int(r["e_rss"]) for r in rs) / 2**20, dr=max(int(r["d_rss"]) for r in rs) / 2**20)
    def pooled(name, sel=lambda f: True):
        ts = [tot(R, name, sel) for R in S]
        assert all(x["n"] == ts[0]["n"] for x in ts), name
        return dict(e=sum(x["e"] for x in ts) / len(ts), d=sum(x["d"] for x in ts) / len(ts), z=ts[0]["z"], n=ts[0]["n"],
                    er=max(x["er"] for x in ts), dr=max(x["dr"] for x in ts), per=ts)
    def per(t, b, k): return " / ".join(pc(x[k], y[k]) for x, y in zip(t["per"], b["per"]))
    STEPS = [("base p4j-r8 (= IK)", "p4j-r8-%s"), ("BW alone (= BW+IK; p4j-bw)", "p4j-bw-%s"), ("HW alone (p4j-hw)", "p4j-hw-%s"),
             ("integrated p4j-r9", "p4j-r9-%s"), ("A/A p4j-r8-aa", "p4j-r8-aa-%s")]
    print("Sessions: %d (4T, pw_r9.py, median of 5 walls per file; sums over 30 files; mean of the sessions)." % len(S))
    print("BW, IK and IP changed no codec file: IK = base, BW+IK = BW = p4j-bw (text identical to p4j-r8).")
    print()
    print("| preset | arm | enc s (per session) | dec s (per session) | enc vs base (per session) | dec vs base (per session) | out bytes | max RSS enc / dec MiB |")
    print("|---|---|---|---|---|---|---:|---|")
    for p in PRE:
        b = pooled("p4j-r8-" + p)
        for lab, fmt in STEPS:
            t = pooled(fmt % p)
            assert t["z"] == b["z"], (lab, p, "bytes differ")
            print("| %s | %s | %.3f (%s) | %.3f (%s) | %s (%s) | %s (%s) | %s | %.1f / %.1f |" % (p, lab, t["e"], " / ".join("%.2f" % x["e"] for x in t["per"]),
                  t["d"], " / ".join("%.2f" % x["d"] for x in t["per"]), pc(t["e"], b["e"]), per(t, b, "e"), pc(t["d"], b["d"]), per(t, b, "d"),
                  format(t["z"], ","), t["er"], t["dr"]))
    print()
    print("4T encode stack rule (stack worse than its best single lane by >= 0.3%: keep the best subset):")
    for p in PRE:
        v = {lab: pooled(fmt % p)["e"] for lab, fmt in STEPS[:4]}
        best = min(("BW alone (= BW+IK; p4j-bw)", "HW alone (p4j-hw)"), key=lambda l: v[l])
        d = (v["integrated p4j-r9"] / v[best] - 1) * 100
        print("- %s: best single %s %.3f s, integrated %.3f s: %+.2f%% -> %s" % (p, best, v[best], v["integrated p4j-r9"], d, "stack kept" if d < 0.3 else "STACK WORSE"))
    print()
    # ROUND9.md section 1: F2-30 encode official bar <= 4,286.8 ms (-1.07% vs c18 official); dev aim fast <= 0.985 x
    # c18 in-session; a win is <= 0.994 x c18 in-session.
    print("| build | F2 fast vs c18, 4T | set | base enc / dec s | build enc / dec s | c18 enc / dec s | 0.994 x c18 enc / dec | 0.985 x c18 enc (lane aim) | build vs c18 enc / dec (per session) | verdict |")
    print("|---|---|---|---|---|---|---|---|---|---|")
    for bl, arm in (("integrated p4j-r9", "p4j-r9-"), ("HW alone", "p4j-hw-"), ("BW alone", "p4j-bw-"), ("base p4j-r8", "p4j-r8-")):
      for st, sel in SETS[:2]:
        b = pooled("p4j-r8-fast", sel); n = pooled(arm + "fast", sel); c = pooled("c18", sel)
        w = ["enc " + verdict(n["e"], c["e"]), "dec " + verdict(n["d"], c["d"])]
        print("| %s | fast | %s | %.3f / %.3f | %.3f / %.3f | %.3f / %.3f | %.3f / %.3f | %.3f | %s / %s (%s; %s) | %s |" % (bl, st, b["e"], b["d"], n["e"], n["d"], c["e"], c["d"],
              0.994 * c["e"], 0.994 * c["d"], 0.985 * c["e"], pc(n["e"], c["e"]), pc(n["d"], c["d"]), per(n, c, "e"), per(n, c, "d"), ", ".join(w)))
    print()
    print("| build | mix vs c18, 4T | set | build enc / dec s | c18 enc / dec s | build vs c18 enc / dec | verdict |")
    print("|---|---|---|---|---|---|---|")
    for st, sel in SETS[:2]:
        n = pooled("p4j-r9-mix", sel); c = pooled("c18", sel)
        print("| integrated p4j-r9 | mix | %s | %.3f / %.3f | %.3f / %.3f | %s / %s | %s |" % (st, n["e"], n["d"], c["e"], c["d"], pc(n["e"], c["e"]), pc(n["d"], c["d"]),
              "enc " + verdict(n["e"], c["e"]) + ", dec " + verdict(n["d"], c["d"])))
    print()
    c = pooled("c18"); print("c18 max RSS enc / dec MiB: %.1f / %.1f" % (c["er"], c["dr"]))
