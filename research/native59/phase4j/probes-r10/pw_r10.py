#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): copy of probes-r9/pw_r9.py for the round-10 stacking at 4T: the base and its A/A arm are
# p4j-r9 and p4j-r9-aa (were p4j-r8 and p4j-r8-aa); the base's arm names are p4j-r9-<preset>; nothing else changed.
# CLAUDE 2026-12-27 (lane R9): copy of probes-r8/pw_r8.py for the round-9 stacking at 4T: the base and its A/A arm are
# p4j-r8 and p4j-r8-aa (were p4j-r7c and p4j-r7c-aa); the base's arm names are p4j-r8-<preset>; nothing else changed.
# CLAUDE 2026-12-26 (lane R8): copy of probes-r7/pw_r7.py for the round-8 stacking at 4T: the base and its A/A arm are
# p4j-r7c and p4j-r7c-aa (were p4j-r6fix and p4j-r6fix-aa); nothing else changed.
# CLAUDE 2026-12-25 (lane R7): copy of probes-e1/pw_e1.py for the round-7 stacking at 4T. Changes: the base is
# p4j-r6fix (was p4j-r6p0), and the A/A arm is p4j-r6fix-aa at every preset in PW_PRESETS (was fast only).
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Lane E1's wall-time and peak runs: a copy of measure R5's
# probes-r5m/pw.py (branch claude/p4j-r5-measure) with three changes: the codecs are the base (p4j-r6p0), lane E1's
# binary (E1BIN, default bench/bin/p4j-e1), c18 and an A/A arm of the base, at the presets in PW_PRESETS (default
# "9 10": mix and fast); every case runs PW_RUNS times (default 5: the keep rule of ROUND6.md lane E1 takes the median
# of 5), alternated forward / reversed; decode only with PW_DEC=1. For every panel file and codec: input and output
# bytes, the runs' walls, their median, user+sys of the median run, the maximum ru_maxrss and peak footprint. The
# round trip is checked with cmp. Development rows, not timing.
#   pw_e1.py THREADS ROWS.tsv TMPDIR [PANEL.tsv]   (resumes: (file, codec) pairs already in ROWS are skipped)
import os, subprocess, sys

BIN = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin"
PANEL = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/panel-%s.tsv"
T = sys.argv[1]; ROWS = sys.argv[2]; TMP = sys.argv[3]
os.makedirs(TMP, exist_ok=True)
RUNS = int(os.environ.get("PW_RUNS", "5"))
DEC = os.environ.get("PW_DEC", "0") == "1"
E1 = os.environ.get("E1BIN", BIN + "/p4j-e1")
NAMES = {"7": "auto", "8": "lite", "9": "mix", "10": "fast", "11": "strong", "12": "auto12"}


def kw(path, pol=None):
    env = {"KW_THREADS": T}
    if pol: env["KW_POLICY"] = pol
    return (env, lambda i, o: [path, "c", i, o], lambda i, o: [path, "d", i, o], None)


CODECS = []
for p in os.environ.get("PW_PRESETS", "9 10").split():
    CODECS += [("p4j-r9-" + NAMES[p], *kw(BIN + "/p4j-r9", p))]
    # PW_ARMS: "name=path ..." (default e1=$E1BIN): one arm p4j-<name>-<preset> per binary
    for a in os.environ.get("PW_ARMS", "e1=" + E1).split():
        nm, path = a.split("=", 1)
        CODECS += [("p4j-%s-%s" % (nm, NAMES[p]), *kw(path, p))]
if os.environ.get("PW_C18", "1") == "1": CODECS += [("c18", *kw(BIN + "/c18"))]
for p in os.environ.get("PW_PRESETS", "9 10").split():   # A/A arms: the noise floor of this run
    CODECS += [("p4j-r9-aa-" + NAMES[p], *kw(BIN + "/p4j-r9-aa", p))]
if os.environ.get("PW_REV") == "1": CODECS.reverse()   # session 2: the other order
COLS = ["file", "codec", "threads", "in", "out"] + ["e%d" % (k + 1) for k in range(RUNS)] + \
       ["e_med", "e_cpu", "e_rss", "e_fp"] + ["d%d" % (k + 1) for k in range(RUNS)] + ["d_med", "d_cpu", "d_rss", "d_fp"]


def timed(argv, env, out, mode):
    e = dict(os.environ); e.pop("KW_POLICY", None); e.pop("KW_THREADS", None); e.update(env)
    if os.path.exists(out): os.unlink(out)
    r = subprocess.run(["/usr/bin/time", "-l"] + argv, env=e, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    err = r.stderr.decode("utf-8", "replace")
    if r.returncode: raise SystemExit(f"FAILED rc={r.returncode}: {argv}\n{err}")
    v = {}
    for line in err.splitlines():
        p = line.split()
        if len(p) >= 2 and p[0].isdigit(): v[" ".join(p[1:])] = int(p[0])
        if "real" in p and "user" in p:
            v["real"] = float(p[0]); v["cpu"] = float(p[p.index("user") - 1]) + float(p[p.index("sys") - 1])
    return v["real"], v["cpu"], v["maximum resident set size"], v["peak memory footprint"]


def main():
    done = set()
    if os.path.exists(ROWS):
        for l in list(open(ROWS))[1:]:
            c = l.split("\t"); done.add((c[0], c[1]))
    else:
        open(ROWS, "w").write("\t".join(COLS) + "\n")
    files = []
    panels = [sys.argv[4]] if len(sys.argv) > 4 else [PANEL % p for p in ("quick", "rest")]
    for p in panels:
        files += [l.rstrip("\n").split("\t")[3] for l in open(p) if l.strip() and not l.startswith("#")]
    for path in files:
        todo = [c for c in CODECS if (path, c[0]) not in done]
        if not todo: continue
        frame = {c[0]: f"{TMP}/{i}.z" for i, c in enumerate(todo)}
        res = {c[0]: {"c": [], "d": []} for c in todo}
        for op in (("c", "d") if DEC else ("c",)):
            for r in range(RUNS):
                for name, env, enc, dec, mode in (todo if r % 2 == 0 else todo[::-1]):
                    if op == "c":
                        res[name]["c"].append(timed(enc(path, frame[name]), env, frame[name], mode))
                    else:
                        out = f"{TMP}/x"
                        res[name]["d"].append(timed(dec(frame[name], out), env, out, mode))
                        if subprocess.run(["cmp", "-s", out, path]).returncode:
                            raise SystemExit(f"ROUND TRIP WRONG {name} T={T} {path}")
                        os.unlink(out)
        if not DEC:  # one decode per codec for the round trip
            for name, env, enc, dec, mode in todo:
                out = f"{TMP}/x"
                timed(dec(frame[name], out), env, out, mode)
                if subprocess.run(["cmp", "-s", out, path]).returncode:
                    raise SystemExit(f"ROUND TRIP WRONG {name} T={T} {path}")
                os.unlink(out)
        with open(ROWS, "a") as f:
            for name, *_ in todo:
                row = [path, name, T, os.path.getsize(path), os.path.getsize(frame[name])]
                for op in ("c", "d"):
                    rs = res[name][op]
                    if not rs:
                        row += [""] * RUNS + ["", "", "", ""]
                        continue
                    med = sorted(rs, key=lambda x: x[0])[len(rs) // 2]
                    row += [f"{x[0]:.3f}" for x in rs] + [f"{med[0]:.3f}", f"{med[1]:.3f}",
                            max(x[2] for x in rs), max(x[3] for x in rs)]
                f.write("\t".join(str(x) for x in row) + "\n")
        for fr in frame.values():
            if os.path.exists(fr): os.unlink(fr)
        print(f"T={T} {os.path.basename(path)[:40]} done", flush=True)


main()
