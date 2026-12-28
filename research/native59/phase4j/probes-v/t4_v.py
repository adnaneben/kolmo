#!/usr/bin/env python3
"""t4_v.py: four-thread ENCODE wall-time table for lane V (Claude, 2026-12-24). CLAUDE 2026-12-24 (lane V): new file,
not Codex code; derived from the coordinator's bench/t4_r4.py (lane R4). NOT OFFICIAL TIMING.

Lane V changes only the encoder's suffix sort, so this script times encodes: for every file of the 30-file panel and
every codec below, REPS encodes (KW_THREADS=T), codecs interleaved per file and the order of the arms reversed on
every other file (old and new back to back); wall time by perf_counter around the process, peak memory footprint and
max RSS from /usr/bin/time -l of the median run. Each output is decoded once (one thread) and compared with the input.
Rows: file codec in out e1..eREPS e_med e_mem e_rss.

Usage:  t4_v.py run ROWS.tsv T REPS NEW_BIN BASE_BIN C18_BIN [POLICIES]    (POLICIES default "10 9")
        t4_v.py sum ROWS.tsv
"""
import os, re, subprocess, sys, tempfile, time

PANEL = "/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/levels-speed-20261216/files.tsv"


def timed(cmd):
    t0 = time.perf_counter()
    r = subprocess.run(["/usr/bin/time", "-l", "/bin/sh", "-c", cmd], capture_output=True, text=True)
    wall = time.perf_counter() - t0
    if r.returncode: raise SystemExit(f"FAILED rc={r.returncode}: {cmd}\n{r.stderr[-400:]}")
    mem = int(re.search(r"(\d+)\s+peak memory footprint", r.stderr).group(1))
    rss = int(re.search(r"(\d+)\s+maximum resident set size", r.stderr).group(1))
    return wall, mem, rss


def run(rows, T, reps, new, base, c18, policies="10 9"):
    T, reps = int(T), int(reps)
    codecs = []
    for p in policies.split():
        codecs += [(f"sf-{p}", f"exec env KW_THREADS={T} KW_POLICY={p} {base} c {{i}} {{o}}", base),
                   (f"v-{p}", f"exec env KW_THREADS={T} KW_POLICY={p} {new} c {{i}} {{o}}", new)]
    codecs += [("c18", f"exec env KW_THREADS={T} {c18} c {{i}} {{o}}", c18)]
    codecs += [(f"sf-{policies.split()[0]}-aa", codecs[0][1], base)]
    done = set()
    if os.path.exists(rows):
        for l in list(open(rows))[1:]:
            c = l.split("\t"); done.add((c[0], c[1]))
    else:
        open(rows, "w").write("\t".join(["file", "codec", "in", "out"] + [f"e{k+1}" for k in range(reps)]
                                        + ["e_med", "e_mem", "e_rss"]) + "\n")
    files = [l.rstrip("\n").split("\t")[3] for l in open(PANEL) if l.strip()]
    tmp = tempfile.mkdtemp(prefix="t4v.")
    o, d = tmp + "/o", tmp + "/d"
    for fi, path in enumerate(files):
        order = codecs if fi % 2 == 0 else list(reversed(codecs))
        for name, enc, binp in order:
            if (path, name) in done: continue
            runs = [timed(enc.format(i=path, o=o)) for _ in range(reps)]
            med = sorted(runs)[len(runs) // 2]
            subprocess.run([binp, "d", o, d], check=True, env=dict(os.environ, KW_THREADS="1"))
            if subprocess.run(["cmp", "-s", d, path]).returncode: raise SystemExit(f"ROUND TRIP WRONG {name} {path}")
            row = [path, name, os.path.getsize(path), os.path.getsize(o), *[f"{w:.4f}" for w, _, _ in runs],
                   f"{med[0]:.4f}", med[1], med[2]]
            with open(rows, "a") as f: f.write("\t".join(str(x) for x in row) + "\n")
            print(f"{name:10s} {os.path.basename(path)[:40]:40s} enc {med[0]:.3f}s", flush=True)
    for p in (o, d):
        if os.path.exists(p): os.unlink(p)
    os.rmdir(tmp)


def summ(rows):
    L = [l.rstrip("\n").split("\t") for l in open(rows)]
    H, R = L[0], [dict(zip(L[0], r)) for r in L[1:]]
    names = []
    for r in R:
        if r["codec"] not in names: names.append(r["codec"])
    print("| codec | files | bytes in | bytes out | enc s (sum of medians) | enc MB/s | max footprint MiB | max RSS MiB |")
    print("|---|---:|---:|---:|---:|---:|---:|---:|")
    for name in names:
        rs = [r for r in R if r["codec"] == name]
        n = sum(int(r["in"]) for r in rs); z = sum(int(r["out"]) for r in rs)
        e = sum(float(r["e_med"]) for r in rs)
        print(f"| {name} | {len(rs)} | {n:,} | {z:,} | {e:.3f} | {n/e/1e6:.1f} | "
              f"{max(int(r['e_mem']) for r in rs)/2**20:.1f} | {max(int(r['e_rss']) for r in rs)/2**20:.1f} |")


if __name__ == "__main__":
    {"run": run, "sum": summ}[sys.argv[1]](*sys.argv[2:])
