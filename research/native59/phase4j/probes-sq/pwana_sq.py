#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only (after claude/p4j-dq's probes-dq/pwana.py). Tables of SQ's
# pwsq.py rows (slot 1, 4T; also usable on 1T pw rows): per session and per arm the output bytes (30 files), sums of
# median encode / decode walls on 30 and on 29 files (29 = without corpus-grp3.bzip2.zip, decision 7), the change
# against the same preset's p4j-r9 arm (A/A p4j-r9-aa-fast against p4j-r9-fast), the ratio to c18 of the same
# session, the preset maxima of ru_maxrss (max of 3 runs per file, max over files), every file whose ru_maxrss moves
# by more than 1 MiB against p4j-r9, and every file where an arm's ru_maxrss is above c18's (decision 2). Then
# ROUND10.md's verdict lines: fast 29-file 4T encode and decode <= 0.985 x c18 (per session), the gain against p4j-r9
# fast in seconds against the 0.26 s (encode) / 0.21 s (decode) bars, and the K4 rule (K4 at least 0.6% faster than
# plain 1 MiB at 4T on 30 files with bytes no larger).
#   python3 pwana_sq.py ROWS.tsv [ROWS2.tsv ...]
import sys, os
ZIP = "corpus-grp3.bzip2.zip"
MiB = 2 ** 20
def load(p):
    R = {}
    for l in list(open(p))[1:]:
        f = l.rstrip("\n").split("\t")
        R[(f[1], f[0])] = dict(out=int(f[4]), e=float(f[8]), d=float(f[15]), er=int(f[10]), dr=int(f[17]))
    return R
def base(c):
    if c == "c18": return None
    if c.startswith("p4j-r9-aa"): return "p4j-r9-" + c.rsplit("-", 1)[1]
    return "p4j-r9-" + c.rsplit("-", 1)[1]
def sums(R, c, files):
    return sum(R[(c, f)]["e"] for f in files), sum(R[(c, f)]["d"] for f in files)
S = {}
for p in sys.argv[1:]:
    R = load(p); S[p] = R
    arms = []
    for (c, f) in R:
        if c not in arms: arms.append(c)
    order = sorted(arms, key=lambda c: (c == "c18", not c.startswith("p4j-r9-") or c.startswith("p4j-r9-aa"), c.rsplit("-", 1)[-1], c))
    files30 = sorted({f for (c, f) in R if c == "c18"})
    files29 = [f for f in files30 if os.path.basename(f) != ZIP]
    ce30, cd30 = sums(R, "c18", files30); ce29, cd29 = sums(R, "c18", files29)
    print("### %s (%d files)\n" % (os.path.basename(p), len(files30)))
    print("| arm | bytes (30) | enc 30 s | vs r9 | enc / c18 | dec 30 s | vs r9 | dec / c18 | enc 29 s | vs r9 | / c18 | dec 29 s | vs r9 | / c18 | max enc / dec RSS MiB |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---|")
    for c in order:
        if any((c, f) not in R for f in files30): continue
        e30, d30 = sums(R, c, files30); e29, d29 = sums(R, c, files29)
        b = base(c)
        def vs(x, y): return "-" if b is None or c == b else "%+.2f%%" % (100 * (x / y - 1))
        if b and c != b:
            be30, bd30 = sums(R, b, files30); be29, bd29 = sums(R, b, files29)
        else:
            be30 = bd30 = be29 = bd29 = 1
        me = max(R[(c, f)]["er"] for f in files30) / MiB; md = max(R[(c, f)]["dr"] for f in files30) / MiB
        print("| %s | %s | %.3f | %s | %.4f | %.3f | %s | %.4f | %.3f | %s | %.4f | %.3f | %s | %.4f | %.1f / %.1f |" % (
            c, format(sum(R[(c, f)]["out"] for f in files30), ","), e30, vs(e30, be30), e30 / ce30, d30, vs(d30, bd30), d30 / cd30,
            e29, vs(e29, be29), e29 / ce29, d29, vs(d29, bd29), d29 / cd29, me, md))
    print()
    # verdict lines
    fe29, fd29 = sums(R, "p4j-r9-fast", files29)
    for o in [c for c in order if c.endswith("-fast") and c.startswith("p4j-sq-")]:
        oe29, od29 = sums(R, o, files29)
        print("- verdict %s: 29-file 4T enc %.3f s = %.4f x c18 (%s 0.985), dec %.3f s = %.4f x c18 (%s 0.985); gain vs p4j-r9 fast enc %.3f s (bar 0.26: %s), dec %.3f s (bar 0.21: %s)" % (
            o, oe29, oe29 / ce29, "<=" if oe29 <= 0.985 * ce29 else ">", od29, od29 / cd29, "<=" if od29 <= 0.985 * cd29 else ">",
            fe29 - oe29, "met" if fe29 - oe29 >= 0.26 else "NOT met", fd29 - od29, "met" if fd29 - od29 >= 0.21 else "NOT met"))
    for pr in ("lite", "mix", "fast"):
        a, k = "p4j-sq-o1m-" + pr, "p4j-sq-o1mK4-" + pr
        if all((x, f) in R for x in (a, k) for f in files30):
            ae, ad = sums(R, a, files30); ke, kd = sums(R, k, files30)
            ab = sum(R[(a, f)]["out"] for f in files30); kb = sum(R[(k, f)]["out"] for f in files30)
            print("- K4 rule %s: K4 vs plain 1 MiB, 30 files: enc %+.2f%%, dec %+.2f%%, bytes %+d" % (pr, 100 * (ke / ae - 1), 100 * (kd / ad - 1), kb - ab))
    print()
    print("Files whose ru_maxrss moves by more than 1 MiB against p4j-r9 (same preset; enc / dec MiB):\n")
    for c in order:
        b = base(c)
        if b is None or c == b: continue
        mv = []
        for f in files30:
            if (c, f) not in R or (b, f) not in R: continue
            v, w = R[(c, f)], R[(b, f)]
            if abs(v["er"] - w["er"]) > MiB or abs(v["dr"] - w["dr"]) > MiB:
                mv.append("%s %.1f->%.1f / %.1f->%.1f" % (os.path.basename(f)[:26], w["er"] / MiB, v["er"] / MiB, w["dr"] / MiB, v["dr"] / MiB))
        print("- %s: %s" % (c, "; ".join(mv) if mv else "none"))
    print("\nFiles where an arm's ru_maxrss is above c18's on the same file (decision 2's 'every file' reading; enc / dec MiB, arm vs c18):\n")
    for c in order:
        if c == "c18": continue
        up = []
        for f in files30:
            v, w = R[(c, f)], R[("c18", f)]
            s = []
            if v["er"] > w["er"]: s.append("enc %.1f vs %.1f" % (v["er"] / MiB, w["er"] / MiB))
            if v["dr"] > w["dr"]: s.append("dec %.1f vs %.1f" % (v["dr"] / MiB, w["dr"] / MiB))
            if s: up.append("%s %s" % (os.path.basename(f)[:26], ", ".join(s)))
        print("- %s: %s" % (c, "; ".join(up) if up else "none"))
    print()
if len(S) == 2:
    (p1, R1), (p2, R2) = S.items()
    print("### mean of the two sessions (29 files, s)\n")
    files29 = sorted({f for (c, f) in R1 if c == "c18" and os.path.basename(f) != ZIP})
    print("| arm | enc 29 | / c18 | dec 29 | / c18 | enc vs r9 s | dec vs r9 s |")
    print("|---|---:|---:|---:|---:|---:|---:|")
    def m(c):
        a = [sums(R, c, files29) for R in (R1, R2)]
        return (a[0][0] + a[1][0]) / 2, (a[0][1] + a[1][1]) / 2
    ce, cd = m("c18")
    for c in sorted({c for (c, f) in R1} & {c for (c, f) in R2}):
        if c == "c18" or not c.endswith(("-fast", "-mix", "-lite")): continue
        e, d = m(c); b = base(c); be, bd = m(b)
        print("| %s | %.3f | %.4f | %.3f | %.4f | %+.3f | %+.3f |" % (c, e, e / ce, d, d / cd, e - be, d - bd))
    print("| c18 | %.3f | 1 | %.3f | 1 | | |" % (ce, cd))
