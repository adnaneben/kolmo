#!/usr/bin/env python3
"""Sizes of the SQLite corpus under Kolmo builds and leader tools, one thread each (no timing).

    python3 -I benchmark/sqlite/measure.py CORPUS ROWS.jsonl TOOL[,TOOL...] [KOLMO_LABEL=PATH ...]

TOOL: kolmo (every KOLMO_LABEL at -3 -5 -9 -U, or the levels in SQL_LEVELS; -U+ is -U with KOLMO_REBUILD=1, the
`e` switch that turns the route on), xz, zstd, brotli, paq8px (files <= 12 MiB), cmix (files <= 1.1 MiB).
Rows already in ROWS.jsonl (same file, tool, setting) are skipped, so a run can be resumed. Kolmo rows also check the
round trip (decode and compare SHA-256).
"""
import hashlib, json, os, subprocess, sys, tempfile

corpus, rows_path, tools = sys.argv[1], sys.argv[2], sys.argv[3].split(",")
kolmos = dict(a.split("=", 1) for a in sys.argv[4:])
B = "/opt/homebrew/bin/"
done = set()
if os.path.exists(rows_path):
    for l in open(rows_path):
        r = json.loads(l); done.add((r["file"], r["tool"], r["setting"]))
files = []
for split in ("dev", "holdout"):
    d = os.path.join(corpus, split)
    for f in sorted(os.listdir(d)):
        files.append((split, f, os.path.join(d, f)))
tmp = tempfile.mkdtemp()


ENV_OFF = {k: v for k, v in os.environ.items() if k != "KOLMO_REBUILD"}
ENV_ON = dict(ENV_OFF, KOLMO_REBUILD="1")


def sh(cmd, stdout=None, env=ENV_OFF):
    subprocess.run(cmd, check=True, stdout=stdout, stderr=subprocess.DEVNULL, env=env)


def size_of(cmd, env=ENV_OFF):
    out = os.path.join(tmp, "o")
    with open(out, "wb") as o:
        sh(cmd, stdout=o, env=env)
    return os.path.getsize(out), out


def emit(split, f, n, tool, setting, size, ok=None):
    r = {"file": f, "split": split, "n": n, "tool": tool, "setting": setting, "size": size}
    if ok is not None:
        r["roundtrip"] = ok
    with open(rows_path, "a") as w:
        w.write(json.dumps(r) + "\n")
    print(json.dumps(r), flush=True)


for split, f, p in files:
    n = os.path.getsize(p)
    sha = hashlib.sha256(open(p, "rb").read()).hexdigest()
    jobs = []
    if "kolmo" in tools:
        for lab, k in kolmos.items():
            for lv in os.environ.get("SQL_LEVELS", "-3 -5 -9 -U").split():
                jobs.append((lab, lv, [k, "-T1", "-q", "-U" if lv == "-U+" else lv, "-c", p], k))
    if "xz" in tools:
        jobs.append(("xz", "-9e", [B + "xz", "-T1", "-9e", "-c", p], None))
    if "zstd" in tools:
        jobs.append(("zstd", "--ultra -22", [B + "zstd", "-T1", "-q", "--ultra", "-22", "-c", p], None))
    if "brotli" in tools:
        jobs.append(("brotli", "-q11 -w24", [B + "brotli", "-q", "11", "-w", "24", "-c", p], None))
    for lab, st, cmd, k in jobs:
        if (f, lab, st) in done:
            continue
        z, out = size_of(cmd, ENV_ON if st == "-U+" else ENV_OFF)
        ok = None
        if k:
            dec = os.path.join(tmp, "d")
            with open(dec, "wb") as o:
                sh([k, "-T1", "-q", "-d", "-c", out], stdout=o)
            ok = hashlib.sha256(open(dec, "rb").read()).hexdigest() == sha
            os.remove(dec)
        emit(split, f, n, lab, st, z, ok)
    if "paq8px" in tools and n <= 12 << 20 and (f, "paq8px", "-8") not in done:
        out = os.path.join(tmp, "p.paq")
        try:                                   # paq8px aborts on some inputs: the row records the failure
            sh([B + "paq8px", "-8", p, out], stdout=subprocess.DEVNULL)
            emit(split, f, n, "paq8px", "-8", os.path.getsize(out)); os.remove(out)
        except subprocess.CalledProcessError:
            emit(split, f, n, "paq8px", "-8", None)
    if "cmix" in tools and n <= 1100 << 10 and (f, "cmix", "-c") not in done:
        out = os.path.join(tmp, "c.cmix")
        try:
            sh([B + "cmix", "-c", p, out], stdout=subprocess.DEVNULL)
            emit(split, f, n, "cmix", "-c", os.path.getsize(out)); os.remove(out)
        except subprocess.CalledProcessError:
            emit(split, f, n, "cmix", "-c", None)
