#!/usr/bin/env python3
"""Size effect map of the columnar route (codec 57) behind the rebuild switch: -U against -Ue, per file, in bytes.

usage: emap.py run <kolmo> <corpus dir> <rows.tsv> [--t4]     (corpus dir holds dev/ and holdout/)
       emap.py summary <rows.tsv>

run: for every file, one thread, niced: the -U frame and the -Ue frame (bytes and SHA-256), the first block's codec
of the -Ue frame, and a decode of the -Ue frame compared with the file. --t4 also writes the -Ue frame at -T4 and
records whether it equals the -T1 one. One row per file, appended; a file with a row is skipped, so a stopped run
resumes. No wall times are recorded: timing goes through the shared queue (benchmark/columnar/timing_e.py).

summary: totals per split and per kind (the part of the name after the data set), the routed files, any file that is
larger with e, does not round-trip or depends on the thread count, and the worst (largest -Ue / -U) file.
"""
import hashlib, os, subprocess, sys

HDR, IDX = 32, 16
COLS = ["split", "file", "bytes", "U", "Ue", "U_sha", "Ue_sha", "codec_Ue", "roundtrip", "t4_same"]


def frame(k, flags, path):
    return subprocess.run(["nice", "-n", "15", k, *flags, "-c", path], stdout=subprocess.PIPE, check=True).stdout


def run(k, corpus, out, t4):
    done = set()
    if os.path.exists(out):
        for line in open(out):
            p = line.rstrip("\n").split("\t")
            if p[0] != "split": done.add((p[0], p[1]))
    else:
        open(out, "w").write("\t".join(COLS) + "\n")
    env = {x: v for x, v in os.environ.items() if x not in ("KOLMO_REBUILD", "KOLMO_MEMLIMIT")}
    os.environ.clear(); os.environ.update(env)
    for split in ("dev", "holdout"):
        d = os.path.join(corpus, split)
        for name in sorted(os.listdir(d)):
            if (split, name) in done or name.startswith("."): continue
            path = os.path.join(d, name); data = open(path, "rb").read()
            a = frame(k, ["-U", "-T1"], path); b = frame(k, ["-Ue", "-T1"], path)
            codec = b[HDR + 12] if int.from_bytes(b[20:24], "little") == 1 else -1
            back = subprocess.run(["nice", "-n", "15", k, "-d", "-c"], input=b, stdout=subprocess.PIPE).stdout
            same4 = "-"
            if t4 and codec == 57: same4 = "1" if frame(k, ["-Ue", "-T4"], path) == b else "0"
            row = [split, name, len(data), len(a), len(b), hashlib.sha256(a).hexdigest()[:16], hashlib.sha256(b).hexdigest()[:16],
                   codec, int(back == data), same4]
            with open(out, "a") as f: f.write("\t".join(str(x) for x in row) + "\n")
            print(*row, flush=True)


def kind_of(name):   # gaia.snappy_v2_nodict.parquet -> snappy_v2_nodict.parquet
    return name.split(".", 1)[1] if "." in name else name


def summary(out):
    rows = [dict(zip(COLS, line.rstrip("\n").split("\t"))) for line in open(out)][1:]
    for r in rows:
        for c in ("bytes", "U", "Ue", "codec_Ue"): r[c] = int(r[c])
    def tot(sel, label):
        if not sel: return
        u = sum(r["U"] for r in sel); e = sum(r["Ue"] for r in sel); n = sum(r["codec_Ue"] == 57 for r in sel)
        print(f"| {label} | {len(sel)} | {n} | {sum(r['bytes'] for r in sel):,} | {u:,} | {e:,} | {e / u:.4f} |")
    print("| set | files | routed | input bytes | -U | -Ue | -Ue / -U |\n|---|---|---|---|---|---|---|")
    tot(rows, "all")
    for sp in ("dev", "holdout"): tot([r for r in rows if r["split"] == sp], sp)
    for kd in sorted({kind_of(r["file"]) for r in rows}): tot([r for r in rows if kind_of(r["file"]) == kd], kd)
    print()
    larger = [r for r in rows if r["Ue"] > r["U"]]; rt = [r for r in rows if r["roundtrip"] != "1"]
    t4 = [r for r in rows if r["t4_same"] == "0"]; nt4 = sum(r["t4_same"] == "1" for r in rows)
    same = [r for r in rows if r["codec_Ue"] != 57]; diff = [r for r in same if r["U_sha"] != r["Ue_sha"]]
    print(f"larger with e: {len(larger)}; round-trip failures: {len(rt)}; -T4 differs from -T1: {len(t4)} (checked {nt4})")
    print(f"not routed: {len(same)} files, {len(same) - len(diff)} with -Ue byte-identical to -U, {len(diff)} not")
    for r in larger + rt + t4 + diff: print("  PROBLEM", r["split"], r["file"], r["U"], r["Ue"], r["roundtrip"], r["t4_same"])
    w = max(rows, key=lambda r: r["Ue"] / r["U"])
    print(f"worst file: {w['split']}/{w['file']}: -U {w['U']:,}, -Ue {w['Ue']:,} ({w['Ue'] / w['U']:.4f})")
    b = min(rows, key=lambda r: r["Ue"] / r["U"])
    print(f"best file: {b['split']}/{b['file']}: -U {b['U']:,}, -Ue {b['Ue']:,} ({b['Ue'] / b['U']:.4f})")
    print("\n| split | file | input bytes | -U | -Ue | -Ue / -U | codec |\n|---|---|---|---|---|---|---|")
    for r in rows:
        print(f"| {r['split']} | {r['file']} | {r['bytes']:,} | {r['U']:,} | {r['Ue']:,} | {r['Ue'] / r['U']:.4f} | {r['codec_Ue']} |")


if __name__ == "__main__":
    if len(sys.argv) >= 5 and sys.argv[1] == "run": run(os.path.abspath(sys.argv[2]), sys.argv[3], sys.argv[4], "--t4" in sys.argv[5:])
    elif len(sys.argv) == 3 and sys.argv[1] == "summary": summary(sys.argv[2])
    else: sys.exit(__doc__)
