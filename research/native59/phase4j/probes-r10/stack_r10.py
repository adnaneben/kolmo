#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): new file, not Codex code (after probes-r9/stack_r9.py). The stacking tables of the
# round-10 integration (ROUND10.md section 5) and the 30- and 29-file tables for F1, F2 and F4 against section 1's
# bars, each with and without lane SC's saving (decision 11: "with" = p4j-r10 as measured; "without" = the base p4j-r9
# in the same session, i.e. SC's shell CRC saving added back; nothing else differs between them). Development rows,
# not timing. LC and LS changed no codec file: +LC = the base, SC+LC = SC = integrated (p4j-r10, text identical to
# p4j-sc); p4j-lc is LC's own build (text identical to p4j-r9).
#   python3 -I stack_r10.py 1T ROWS1.tsv [ROWS2.tsv ...]   bench.py sessions (probes-r10/stack_chain.sh 1T). c/B =
#       cycles per input byte: each session's sum over the files, then the mean of the sessions; per-session changes in
#       brackets.
#   python3 -I stack_r10.py 4T PEAKS_A.tsv [PEAKS_B.tsv]   probes-r10/pw_r10.py sessions: sums of the per-file median
#       walls (s), the largest ru_maxrss per side.
import sys, collections
MODE, FILES = sys.argv[1], sys.argv[2:]
PRE = ("lite", "mix", "fast")
ZIP = "corpus-grp3.bzip2.zip"
def base(f): return f.rsplit("/", 1)[-1]
SETS = [("30 files", lambda f: True), ("29 files (no zip)", lambda f: base(f) != ZIP)]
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
    print("LC and LS changed no codec file: LC alone = p4j-lc (text = p4j-r9), SC+LC = SC alone = p4j-sc (text = p4j-r10).")
    for k, lab in (("ec", "encode"), ("dc", "decode")):
        print()
        print("### 1T %s stack, %s c/B, 30 files" % (lab, lab))
        print()
        print("| preset | base p4j-r9 | SC alone p4j-sc (= SC+LC) | LC alone p4j-lc | integrated p4j-r10 | A/A p4j-r9-aa | best single lane vs stack | rule | %s i/B base / r10 | %s peak fp MiB base / r10 |" % (lab[:3], lab[:3]))
        print("|---|---|---|---|---|---|---|---|---|---|")
        for p in PRE:
            b = pooled("p4j-r9-" + p); s = pooled("p4j-sc-" + p); c = pooled("p4j-lc-" + p); n = pooled("p4j-r10-" + p); a = pooled("p4j-r9-aa-" + p)
            assert b["z"] == s["z"] == c["z"] == n["z"] == a["z"], (p, "bytes differ")
            best = min((("SC", s), ("LC", c)), key=lambda x: x[1][k])
            d = (n[k] / best[1][k] - 1) * 100
            ik = "ei" if k == "ec" else "di"; mk = "em" if k == "ec" else "dm"
            print("| %s | %.2f | %.2f %s (%s) | %.2f %s (%s) | %.2f %s (%s) | %.2f %s (%s) | %s %.2f, stack %.2f: %+.2f%% | %s | %.2f / %.2f | %.2f / %.2f |" % (
                p, cb(b, k), cb(s, k), pc(s[k], b[k]), per(s, b, k), cb(c, k), pc(c[k], b[k]), per(c, b, k),
                cb(n, k), pc(n[k], b[k]), per(n, b, k), cb(a, k), pc(a[k], b[k]), per(a, b, k),
                best[0], cb(best[1], k), cb(n, k), d, "stack kept" if d < 0.3 else "STACK WORSE: keep the best subset",
                b[ik] / b["i"], n[ik] / n["i"], b[mk], n[mk]))
    print()
    print("Bytes (30 files, every arm equal per preset): " + "; ".join("%s %s" % (p, format(pooled("p4j-r10-" + p)["z"], ",")) for p in PRE))
    print()
    print("### Lane SC's headline re-measured on the integrated tree (fast, p4j-r10 vs p4j-r9; same-session rebuilt base p4j-r10-b0)")
    print()
    print("| set | enc r9 -> r10 c/B | enc change (per session) | dec r9 -> r10 c/B | dec change (per session) | instr enc / dec i/B change | A/A enc / dec | r10 vs b0 enc / dec | b0 vs r9 enc / dec |")
    print("|---|---|---|---|---|---|---|---|---|")
    for st, sel in SETS:
        b = pooled("p4j-r9-fast", sel); n = pooled("p4j-r10-fast", sel); a = pooled("p4j-r9-aa-fast", sel); z = pooled("p4j-r10-b0-fast", sel)
        print("| %s | %.2f -> %.2f | %s (%s) | %.2f -> %.2f | %s (%s) | %+.2f / %+.2f | %s / %s | %s / %s | %s / %s |" % (
            st, cb(b, "ec"), cb(n, "ec"), pc(n["ec"], b["ec"]), per(n, b, "ec"), cb(b, "dc"), cb(n, "dc"), pc(n["dc"], b["dc"]), per(n, b, "dc"),
            (n["ei"] - b["ei"]) / b["i"], (n["di"] - b["di"]) / b["i"], pc(a["ec"], b["ec"]), pc(a["dc"], b["dc"]),
            pc(n["ec"], z["ec"]), pc(n["dc"], z["dc"]), pc(z["ec"], b["ec"]), pc(z["dc"], b["dc"])))
    for p in ("lite", "mix"):
        b = pooled("p4j-r9-" + p); n = pooled("p4j-r10-" + p)
        print("| %s 30 files | %.2f -> %.2f | %s (%s) | %.2f -> %.2f | %s (%s) | %+.2f / %+.2f | - | - | - |" % (
            p, cb(b, "ec"), cb(n, "ec"), pc(n["ec"], b["ec"]), per(n, b, "ec"), cb(b, "dc"), cb(n, "dc"), pc(n["dc"], b["dc"]), per(n, b, "dc"),
            (n["ei"] - b["ei"]) / b["i"], (n["di"] - b["di"]) / b["i"]))
    print()
    print("### Rivals, one thread (same sessions): F1, F4, mix vs c18, against ROUND10.md section 1")
    print()
    # ROUND10.md section 1 fixed development bars (R9-measure's in-session readings): F1-29 encode tie 119.74, won
    # 118.32 c/B; F1-29 decode keep (won at 120.67 vs 121.73); F4 lite 1T encode 77.05 c/B (in-session at bsc 77.51).
    BARS = {("fast", "29 files (no zip)"): "enc tie <= 119.74, won <= 118.32; dec keep", ("lite", "30 files"): "enc <= 77.05; dec keep"}
    print("| build (decision 11 reading) | comparison | set | build enc / dec c/B | rival enc / dec c/B | 0.994 x rival enc / dec | build vs rival enc / dec (per session) | bytes build / rival | verdict (in-session) | section 1 fixed dev bar |")
    print("|---|---|---|---|---|---|---|---|---|---|")
    for bl, arm in (("p4j-r10, as measured (SC counts)", "p4j-r10-"), ("p4j-r9, SC's saving added back", "p4j-r9-")):
      for lab, mine, rival in (("F1 fast vs c18", "fast", "c18"), ("F4 lite vs bsc", "lite", "bsc"), ("mix vs c18", "mix", "c18")):
        for st, sel in SETS:
            n = pooled(arm + mine, sel); r = pooled(rival, sel)
            won = ["enc " + verdict(n["ec"], r["ec"]), "dec " + verdict(n["dc"], r["dc"]), "size " + ("won" if n["z"] < r["z"] else "lost")]
            bar = BARS.get((mine, st), "-")
            if (mine, st) == ("fast", "29 files (no zip)"):
                e = cb(n, "ec"); bar += ": enc %.2f -> %s" % (e, "won" if e <= 118.32 else ("tie" if e <= 119.74 else "lost"))
            if (mine, st) == ("lite", "30 files"):
                e = cb(n, "ec"); bar += ": enc %.2f -> %s" % (e, "met" if e <= 77.05 else "not met (%+.2f)" % (e - 77.05))
            print("| %s | %s | %s | %.2f / %.2f | %.2f / %.2f | %.2f / %.2f | %s / %s (%s; %s) | %s / %s | %s | %s |" % (
                bl, lab, st, cb(n, "ec"), cb(n, "dc"), cb(r, "ec"), cb(r, "dc"), 0.994 * cb(r, "ec"), 0.994 * cb(r, "dc"),
                pc(n["ec"], r["ec"]), pc(n["dc"], r["dc"]), per(n, r, "ec"), per(n, r, "dc"), format(n["z"], ","), format(r["z"], ","), ", ".join(won), bar))
    print()
    print("Peak footprint in these rows (bench.py, MiB, max over files and sessions), enc / dec: " + "; ".join(
        "%s %.2f / %.2f" % (a, pooled(a)["em"], pooled(a)["dm"]) for a in
        ("p4j-r9-lite", "p4j-r10-lite", "bsc", "p4j-r9-mix", "p4j-r10-mix", "p4j-r9-fast", "p4j-r10-fast", "p4j-r10-b0-fast", "c18")))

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
    STEPS = [("base p4j-r9", "p4j-r9-%s"), ("SC alone p4j-sc (= SC+LC)", "p4j-sc-%s"), ("integrated p4j-r10", "p4j-r10-%s"), ("A/A p4j-r9-aa", "p4j-r9-aa-%s")]
    print("Sessions: %d (4T, pw_r10.py, median of 5 walls per file; sums over 30 files; mean of the sessions)." % len(S))
    print("LC and LS changed no codec file: LC alone = the base; SC+LC = SC alone (p4j-sc, text identical to p4j-r10).")
    print()
    print("| preset | arm | enc s (per session) | dec s (per session) | enc vs base (per session) | dec vs base (per session) | out bytes | max RSS enc / dec MiB |")
    print("|---|---|---|---|---|---|---:|---|")
    for p in ("fast", "lite", "mix"):
        b = pooled("p4j-r9-" + p)
        for lab, fmt in STEPS:
            t = pooled(fmt % p)
            assert t["z"] == b["z"], (lab, p, "bytes differ")
            print("| %s | %s | %.3f (%s) | %.3f (%s) | %s (%s) | %s (%s) | %s | %.2f / %.2f |" % (p, lab, t["e"], " / ".join("%.2f" % x["e"] for x in t["per"]),
                  t["d"], " / ".join("%.2f" % x["d"] for x in t["per"]), pc(t["e"], b["e"]), per(t, b, "e"), pc(t["d"], b["d"]), per(t, b, "d"),
                  format(t["z"], ","), t["er"], t["dr"]))
    print()
    print("4T stack rule (integrated worse than its best single lane by >= 0.3%: keep the best subset):")
    for p in ("fast", "lite", "mix"):
        for k in ("e", "d"):
            v = {lab: pooled(fmt % p)[k] for lab, fmt in STEPS[:3]}
            best = min(("base p4j-r9", "SC alone p4j-sc (= SC+LC)"), key=lambda l: v[l])   # LC alone = base
            d = (v["integrated p4j-r10"] / v[best] - 1) * 100
            print("- %s %s: best single %s %.3f s, integrated %.3f s: %+.2f%% -> %s" % (p, "enc" if k == "e" else "dec", best, v[best], v["integrated p4j-r10"], d, "stack kept" if d < 0.3 else "STACK WORSE"))
    print()
    # ROUND10.md section 1 (official ms; dev uses in-session ratios): F2-30 encode won <= 0.994 x c18 (official
    # <= 4,289.0 ms); dev aim fast <= 0.985 x c18 in-session. F2-29 enc <= 4,007.2 ms, dec <= 3,399.8 ms (official).
    print("| build (decision 11 reading) | F2 fast vs c18, 4T | set | build enc / dec s | c18 enc / dec s | 0.994 x c18 enc / dec | 0.985 x c18 enc (dev aim) | build vs c18 enc / dec (per session) | verdict |")
    print("|---|---|---|---|---|---|---|---|---|")
    for bl, arm in (("p4j-r10, as measured", "p4j-r10-"), ("p4j-r9, SC's saving added back", "p4j-r9-")):
      for st, sel in SETS:
        n = pooled(arm + "fast", sel); c = pooled("c18", sel)
        w = ["enc " + verdict(n["e"], c["e"]), "dec " + verdict(n["d"], c["d"])]
        print("| %s | fast | %s | %.3f / %.3f | %.3f / %.3f | %.3f / %.3f | %.3f | %s / %s (%s; %s) | %s |" % (bl, st, n["e"], n["d"], c["e"], c["d"],
              0.994 * c["e"], 0.994 * c["d"], 0.985 * c["e"], pc(n["e"], c["e"]), pc(n["d"], c["d"]), per(n, c, "e"), per(n, c, "d"), ", ".join(w)))
    print()
    print("| build | mix vs c18, 4T | set | build enc / dec s | c18 enc / dec s | build vs c18 enc / dec | verdict |")
    print("|---|---|---|---|---|---|---|")
    for st, sel in SETS:
        n = pooled("p4j-r10-mix", sel); c = pooled("c18", sel)
        print("| p4j-r10 | mix | %s | %.3f / %.3f | %.3f / %.3f | %s / %s | %s |" % (st, n["e"], n["d"], c["e"], c["d"], pc(n["e"], c["e"]), pc(n["d"], c["d"]),
              "enc " + verdict(n["e"], c["e"]) + ", dec " + verdict(n["d"], c["d"])))
    print()
    c = pooled("c18"); print("c18 max RSS enc / dec MiB: %.2f / %.2f" % (c["er"], c["dr"]))
