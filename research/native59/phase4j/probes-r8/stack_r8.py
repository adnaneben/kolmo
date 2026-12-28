#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code (after probes-r7/stack_r7.py). The stacking tables of the
# round-8 integration (ROUND8.md section 5 steps 4, 5, 7 and 8). Development rows, not timing.
#   python3 -I stack_r8.py 1T ROWS1.tsv [ROWS2.tsv ...]   bench.py sessions (probes-r8/stack_chain.sh). c/B = cycles per
#       input byte: each session's sum over the files, then the mean of the sessions; per-session changes in brackets.
#       Tables: the merge chain (base p4j-r7c, +IL, +BF, +EL, +DC = p4j-r8; +RX = base, +TF = +EL), the sort stack
#       (base, IL alone, BF alone, IL+BF), the encoder stack (base, EL alone, IL+BF, IL+BF+EL), the 1T decode stack
#       (base, DC alone, p4j-r8), the A/A arm, and F1 (fast vs c18) and F4 (lite vs bsc) on 30 and 29 files against
#       ROUND8.md section 1's bars (a speed count is won at <= 0.994 x the rival).
#   python3 -I stack_r8.py 4T PEAKS_A.tsv [PEAKS_B.tsv]   probes-r8/pw_r8.py sessions: sums of the per-file median walls
#       (encode, decode), the largest ru_maxrss per side, per preset and stage; the A/A arm; F2 (fast vs c18, 4T).
import sys, collections
MODE, FILES = sys.argv[1], sys.argv[2:]
PRE = ("lite", "mix", "fast")
ZIP = "corpus-grp3.bzip2.zip"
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
        t = dict(ts[0])
        for k in ("ec", "dc", "ei", "di"): t[k] = sum(x[k] for x in ts) / len(ts)
        t["em"] = max(x["em"] for x in ts); t["dm"] = max(x["dm"] for x in ts); t["per"] = ts
        assert all(x["z"] == t["z"] and x["n"] == t["n"] for x in ts), name
        return t
    def cb(t, k): return t[k] / t["i"]
    def per(t, b, k): return " / ".join(pc(x[k], y[k]) for x, y in zip(t["per"], b["per"]))
    print("Sessions: %d. c/B = cycles per input byte (each session's sum; mean of the sessions); per-session changes in brackets." % len(S))
    print("+RX and +TF add no code (step-0 NO-GO, recorded, not merged): +RX = base, +TF = +EL.")
    print()
    STEPS = [("base p4j-r7c (= +RX)", "p4j-r7c-%s"), ("+IL", "p4j-r8-s1-%s"), ("+BF", "p4j-r8-s2-%s"),
             ("+EL (= +TF)", "p4j-r8-s3-%s"), ("+DC = p4j-r8", "p4j-r8-%s")]
    print("### Merge chain, one thread, 30 files")
    print()
    print("| preset | stage | out bytes | enc c/B | dec c/B | enc vs base | dec vs base | enc step (per session) | dec step (per session) | enc i/B | dec i/B | peak fp enc / dec MiB |")
    print("|---|---|---:|---:|---:|---:|---:|---|---|---:|---:|---|")
    for p in PRE:
        base = prev = None
        for lab, fmt in STEPS:
            t = pooled(fmt % p)
            if base is None: base = prev = t
            assert t["z"] == base["z"], (lab, p, "bytes differ")
            print("| %s | %s | %s | %.2f | %.2f | %s | %s | %s (%s) | %s (%s) | %.1f | %.1f | %.1f / %.1f |" % (
                p, lab, format(t["z"], ","), cb(t, "ec"), cb(t, "dc"), pc(t["ec"], base["ec"]), pc(t["dc"], base["dc"]),
                pc(t["ec"], prev["ec"]), per(t, prev, "ec"), pc(t["dc"], prev["dc"]), per(t, prev, "dc"),
                t["ei"] / t["i"], t["di"] / t["i"], t["em"], t["dm"]))
            prev = t
    def stack(title, side, rows, single):
        k = "ec" if side == "enc" else "dc"
        print("### " + title)
        print()
        print("| preset | " + " | ".join(l for l, _ in rows) + " | A/A | best single lane vs stack | rule (stack worse by >= 0.3%: keep the best subset) |")
        print("|---|" + "---|" * (len(rows) + 3))
        for p in PRE:
            b = pooled("p4j-r7c-%s" % p); aa = pooled("p4j-r7c-aa-%s" % p)
            cells, val = [], {}
            for lab, fmt in rows:
                t = pooled(fmt % p); val[lab] = t[k]
                cells.append("%.2f (%s) %s" % (cb(t, k), per(t, b, k), pc(t[k], b[k])) if fmt != "p4j-r7c-%s" else "%.2f" % cb(t, k))
            best = min(single, key=lambda l: val[l]); st = rows[-1][0]
            d = (val[st] / val[best] - 1) * 100
            print("| %s | %s | %.2f (%s) %s | %s %.2f, stack %.2f: %+.2f%% | %s |" % (p, " | ".join(cells), cb(aa, k), per(aa, b, k), pc(aa[k], b[k]),
                  best, val[best] / b["i"], val[st] / b["i"], d, "stack kept" if d < 0.3 else "STACK WORSE: keep the best subset"))
        print()
    print()
    stack("Sort stack, one thread, encode c/B (RX changed no code: RX+IL+BF = IL+BF)", "enc",
          [("base", "p4j-r7c-%s"), ("IL alone", "p4j-il-%s"), ("BF alone", "p4j-bf-%s"), ("IL+BF (s2)", "p4j-r8-s2-%s")], ["IL alone", "BF alone"])
    stack("Encoder stack, one thread, encode c/B", "enc",
          [("base", "p4j-r7c-%s"), ("EL alone", "p4j-el-%s"), ("IL+BF (s2)", "p4j-r8-s2-%s"), ("IL+BF+EL (s3)", "p4j-r8-s3-%s")], ["EL alone", "IL+BF (s2)"])
    stack("Decode stack, one thread, decode c/B", "dec",
          [("base", "p4j-r7c-%s"), ("DC alone", "p4j-dc-%s"), ("integrated p4j-r8", "p4j-r8-%s")], ["DC alone"])
    print("### Layout candidate p4j-r8-L2 (bf_emit_counted() noinline) against p4j-r8, one thread")
    print()
    print("| preset | enc L2 vs r8 (per session) | dec L2 vs r8 (per session) | A/A enc / dec (per session) | enc i/B r8 / L2 |")
    print("|---|---|---|---|---|")
    for p in PRE:
        r8 = pooled("p4j-r8-%s" % p); l2 = pooled("p4j-r8-L2-%s" % p); b = pooled("p4j-r7c-%s" % p); aa = pooled("p4j-r7c-aa-%s" % p)
        print("| %s | %s (%s) | %s (%s) | %s / %s (%s; %s) | %.1f / %.1f |" % (p, pc(l2["ec"], r8["ec"]), per(l2, r8, "ec"), pc(l2["dc"], r8["dc"]), per(l2, r8, "dc"),
              pc(aa["ec"], b["ec"]), pc(aa["dc"], b["dc"]), per(aa, b, "ec"), per(aa, b, "dc"), r8["ei"] / r8["i"], l2["ei"] / l2["i"]))
    print()
    print("### Rivals, one thread (same sessions)")
    print()
    # CLAUDE 2026-12-26 (lane R8): both the merge build (arm p4j-r8-*, now bench/bin/p4j-r8-s4) and the final build
    # (arm p4j-r8-L2-*, the same text as the final bench/bin/p4j-r8); ROUND8.md section 1's dev bars in the last column.
    BARS = {("fast", "29 files (no zip)"): (118.33, 120.84), ("lite", "30 files"): (77.03, None)}
    print("| build | comparison | set | base enc / dec c/B | build enc / dec c/B | rival enc / dec c/B | bar (0.994 x rival) enc / dec | build vs rival enc / dec (per session) | bytes build / rival | won? | ROUND8 section 1 dev bar enc / dec c/B |")
    print("|---|---|---|---|---|---|---|---|---|---|---|")
    for bl, arm in (("merge build (s4)", "p4j-r8-"), ("final p4j-r8 (L2 text)", "p4j-r8-L2-")):
      if not S[0].get(arm + "fast"): continue
      for lab, mine, rival in (("F1 fast vs c18", "fast", "c18"), ("F4 lite vs bsc", "lite", "bsc"), ("mix vs c18", "mix", "c18")):
        for st, skip in (("30 files", ()), ("29 files (no zip)", (ZIP,))):
            b = pooled("p4j-r7c-" + mine, skip); n = pooled(arm + mine, skip); r = pooled(rival, skip)
            won = []
            for k, nm in (("ec", "enc"), ("dc", "dec")):
                won.append(nm + (" won" if n[k] <= 0.994 * r[k] else (" tie" if n[k] <= 1.006 * r[k] else " lost")))
            won.append("size " + ("won" if n["z"] < r["z"] else "lost"))
            bar = "-"
            if (mine, st) in BARS:
                be, bd = BARS[(mine, st)]
                bar = "%.2f: %s" % (be, "met" if cb(n, "ec") <= be else "not met (%+.2f)" % (cb(n, "ec") - be))
                if bd: bar += " / %.2f: %s" % (bd, "met" if cb(n, "dc") <= bd else "not met (%+.2f)" % (cb(n, "dc") - bd))
            print("| %s | %s | %s | %.2f / %.2f | %.2f / %.2f | %.2f / %.2f | %.2f / %.2f | %s / %s (%s; %s) | %s / %s | %s | %s |" % (
                bl, lab, st, cb(b, "ec"), cb(b, "dc"), cb(n, "ec"), cb(n, "dc"), cb(r, "ec"), cb(r, "dc"), 0.994 * cb(r, "ec"), 0.994 * cb(r, "dc"),
                pc(n["ec"], r["ec"]), pc(n["dc"], r["dc"]), per(n, r, "ec"), per(n, r, "dc"), format(n["z"], ","), format(r["z"], ","), ", ".join(won), bar))
    print()
    print("Peak memory in these rows is bench.py's footprint (MiB): fast enc / dec %.1f / %.1f, c18 %.1f / %.1f; lite %.1f / %.1f, bsc %.1f / %.1f." % (
        pooled("p4j-r8-fast")["em"], pooled("p4j-r8-fast")["dm"], pooled("c18")["em"], pooled("c18")["dm"],
        pooled("p4j-r8-lite")["em"], pooled("p4j-r8-lite")["dm"], pooled("bsc")["em"], pooled("bsc")["dm"]))
    print()
    print("Per-file webster (fast), enc / dec cycles vs base per session:",
          "; ".join("%s / %s" % (pc(int(R["p4j-r8-fast"][f]["e_cyc"]), int(R["p4j-r7c-fast"][f]["e_cyc"])), pc(int(R["p4j-r8-fast"][f]["d_cyc"]), int(R["p4j-r7c-fast"][f]["d_cyc"])))
                    for R in S for f in R["p4j-r8-fast"] if "webster" in f))

if MODE == "4T":
    S = []
    for fn in FILES:
        R = collections.defaultdict(dict)
        rows = [l.rstrip("\n").split("\t") for l in open(fn)]
        H = rows[0]
        for r in rows[1:]:
            d = dict(zip(H, r)); R[d["codec"]][d["file"]] = d
        S.append(R)
    def tot(R, name, skip=()):
        rs = [r for f, r in R[name].items() if not any(s in f for s in skip)]
        return dict(n=len(rs), e=sum(float(r["e_med"]) for r in rs), d=sum(float(r["d_med"]) for r in rs),
                    z=sum(int(r["out"]) for r in rs), er=max(int(r["e_rss"]) for r in rs) / 2**20, dr=max(int(r["d_rss"]) for r in rs) / 2**20)
    def pooled(name, skip=()):
        ts = [tot(R, name, skip) for R in S]
        return dict(e=sum(x["e"] for x in ts) / len(ts), d=sum(x["d"] for x in ts) / len(ts), z=ts[0]["z"], n=ts[0]["n"],
                    er=max(x["er"] for x in ts), dr=max(x["dr"] for x in ts), per=ts)
    def per(t, b, k): return " / ".join(pc(x[k], y[k]) for x, y in zip(t["per"], b["per"]))
    STEPS = [("base p4j-r7c (= +RX)", "p4j-r7c-%s"), ("+IL (RX+IL)", "p4j-r8s1-%s"), ("+BF (RX+IL+BF)", "p4j-r8s2-%s"),
             ("+EL (= +TF)", "p4j-r8s3-%s"), ("+DC = p4j-r8", "p4j-r8-%s"), ("layout candidate L2", "p4j-r8L2-%s")]
    print("Sessions: %d (4T, pw_r8.py, median of 5 walls per file; sums over 30 files; mean of the sessions)." % len(S))
    print()
    print("| preset | stage | enc s (per session) | dec s (per session) | enc vs base (per session) | dec vs base (per session) | enc step | dec step | max RSS enc / dec MiB |")
    print("|---|---|---|---|---|---|---:|---:|---|")
    for p in PRE:
        base = prev = None
        for lab, fmt in STEPS:
            t = pooled(fmt % p)
            if base is None: base = prev = t
            print("| %s | %s | %.3f (%s) | %.3f (%s) | %s (%s) | %s (%s) | %s | %s | %.1f / %.1f |" % (p, lab, t["e"], " / ".join("%.2f" % x["e"] for x in t["per"]),
                  t["d"], " / ".join("%.2f" % x["d"] for x in t["per"]), pc(t["e"], base["e"]), per(t, base, "e"), pc(t["d"], base["d"]), per(t, base, "d"),
                  pc(t["e"], prev["e"]), pc(t["d"], prev["d"]), t["er"], t["dr"]))
            prev = t
    print()
    print("| preset | A/A enc (per session) | A/A dec (per session) |")
    print("|---|---|---|")
    for p in PRE:
        b = pooled("p4j-r7c-%s" % p); a = pooled("p4j-r7c-aa-%s" % p)
        print("| %s | %s (%s) | %s (%s) |" % (p, pc(a["e"], b["e"]), per(a, b, "e"), pc(a["d"], b["d"]), per(a, b, "d")))
    print()
    # CLAUDE 2026-12-26 (lane R8): merge build (arm r8 = now p4j-r8-s4) and final build (arm r8L2 = the final text);
    # ROUND8.md section 1's F2-30 bar is -1.63% against the base (official 4,346.0 -> 4,275.2 ms).
    print("| build | F2 fast vs c18, 4T | base enc / dec s | build enc / dec s | c18 enc / dec s | bar enc (0.994 x c18) | build vs c18 enc / dec (per session) | won? | F2-30 bar (base -1.63%) |")
    print("|---|---|---|---|---|---|---|---|---|")
    for bl, arm in (("merge build (s4)", "p4j-r8-"), ("final p4j-r8 (L2 text)", "p4j-r8L2-")):
      for st, skip in (("30 files", ()), ("29 files (no zip)", (ZIP,))):
        b = pooled("p4j-r7c-fast", skip); n = pooled(arm + "fast", skip); c = pooled("c18", skip)
        w = ["enc " + ("won" if n["e"] <= 0.994 * c["e"] else ("tie" if n["e"] <= 1.006 * c["e"] else "lost")),
             "dec " + ("won" if n["d"] <= 0.994 * c["d"] else ("tie" if n["d"] <= 1.006 * c["d"] else "lost"))]
        bar = "-" if skip else "%.3f: %s (%s vs base)" % (b["e"] * (1 - 0.0163), "met" if n["e"] <= b["e"] * (1 - 0.0163) else "not met", pc(n["e"], b["e"]))
        print("| %s | %s | %.3f / %.3f | %.3f / %.3f | %.3f / %.3f | %.3f | %s / %s (%s; %s) | %s | %s |" % (bl, st, b["e"], b["d"], n["e"], n["d"], c["e"], c["d"], 0.994 * c["e"],
              pc(n["e"], c["e"]), pc(n["d"], c["d"]), per(n, c, "e"), per(n, c, "d"), ", ".join(w), bar))
    print()
    c = pooled("c18"); print("c18 max RSS enc / dec MiB: %.1f / %.1f" % (c["er"], c["dr"]))
