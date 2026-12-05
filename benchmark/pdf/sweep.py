#!/usr/bin/env python3
"""Gate sweep of the PDF route (plan type 12, tflag 15): sizes only, one thread, one process at a time.

usage: python3 benchmark/pdf/sweep.py run    KOLMO_PDFTUNE CORPUS OUT.tsv [--levels -5,-9,-U] [--gates 4096,1024,256,64] [--arms ...]
       python3 benchmark/pdf/sweep.py report OUT.tsv

KOLMO_PDFTUNE is build/kolmo-pdftune (make build/kolmo-pdftune): the stock command line whose PDF route reads
KOLMO_PDF_GATE (bytes, or "off": the frame main writes), KOLMO_PDF_TRIAL (0: no keep-smaller), KOLMO_PDF_KINDS (settings
mask) and prints its stream statistics with KOLMO_PDF_STATS. CORPUS has dev/ and holdout/ with *.pdf.
An arm is GATE (keep-smaller trial for every stream), GATEn (no trial) or GATEh (trial for contents of 64 KiB and
more); a d after it (64d, 64hd) searches the default zlib strategy only.
Every frame is decoded and compared with its input. Rows are appended, and finished rows are skipped, so a run resumes.
No timing: nothing here measures speed."""
import hashlib, os, subprocess, sys, tempfile

COLS = ["split", "file", "bytes", "level", "arm", "frame_bytes", "streams", "matched", "default", "filtered", "huffman", "rle",
        "fixed", "stored", "rebuilt", "deflate", "inflated", "layout"]

def run(argv):
    kolmo, corpus, out = argv[0], argv[1], argv[2]
    opt = dict(zip(argv[3::2], argv[4::2]))
    levels = opt.get("--levels", "-5,-9,-U").split(",")
    arms = ["off"] + opt.get("--arms", opt.get("--gates", "4096,1024,256,64")).split(",")
    done = set()
    if os.path.exists(out):
        for ln in open(out).read().splitlines()[1:]:
            f = ln.split("\t"); done.add((f[0], f[1], f[3], f[4]))
    else:
        open(out, "w").write("\t".join(COLS) + "\n")
    tmp = tempfile.mkdtemp(prefix="pdfsweep.")
    z, back = os.path.join(tmp, "f.k"), os.path.join(tmp, "f.back")
    for split in ("dev", "holdout"):
        d = os.path.join(corpus, split)
        for name in sorted(f for f in os.listdir(d) if f.endswith(".pdf")):
            p = os.path.join(d, name); want = hashlib.sha256(open(p, "rb").read()).hexdigest()
            for lv in levels:
                for arm in arms:
                    if (split, name, lv, arm) in done: continue
                    env = dict(os.environ); env.pop("KOLMO_MEMLIMIT", None); env["KOLMO_PDF_STATS"] = "1"
                    for k in ("KOLMO_PDF_TRIAL", "KOLMO_PDF_KINDS"): env.pop(k, None)
                    gate = arm.rstrip("ndh"); env["KOLMO_PDF_GATE"] = gate; env["KOLMO_PDF_TRIAL"] = "1"
                    sfx = arm[len(gate):]
                    if "n" in sfx: env["KOLMO_PDF_TRIAL"] = "0"
                    if "h" in sfx: env["KOLMO_PDF_TRIAL"] = "65536"
                    if "d" in sfx: env["KOLMO_PDF_KINDS"] = "1"
                    r = subprocess.run(["nice", "-n", "15", kolmo, lv, "-T", "1", "-f", p, "-o", z], capture_output=True, env=env)
                    if r.returncode: sys.exit(f"encode failed: {name} {lv} {arm}: {r.stderr.decode(errors='replace')[:300]}")
                    st = {}
                    for ln in r.stderr.decode(errors="replace").splitlines():
                        if ln.startswith("pdf streams="):
                            st = dict(kv.split("=") for kv in ln.split()[1:])
                    r = subprocess.run(["nice", "-n", "15", kolmo, "-d", "-T", "1", "-f", z, "-o", back], capture_output=True, env=env)
                    if r.returncode or hashlib.sha256(open(back, "rb").read()).hexdigest() != want:
                        sys.exit(f"ROUND TRIP FAILED: {name} {lv} {arm}")
                    row = [split, name, str(os.path.getsize(p)), lv, arm, str(os.path.getsize(z))] + [st.get(c, "") for c in COLS[6:]]
                    with open(out, "a") as fh: fh.write("\t".join(row) + "\n")
                    print("\t".join(row[:6]), st.get("rebuilt", ""), flush=True)

def load(path):
    rows = [dict(zip(COLS, ln.split("\t"))) for ln in open(path).read().splitlines()[1:]]
    return rows

def report(argv):
    rows = load(argv[0])
    base = {(r["split"], r["file"], r["level"]): int(r["frame_bytes"]) for r in rows if r["arm"] == "off"}
    arms = []
    for r in rows:
        if r["arm"] != "off" and r["arm"] not in arms: arms.append(r["arm"])
    levels = []
    for r in rows:
        if r["level"] not in levels: levels.append(r["level"])
    print("| split | level | arm | files | main bytes | route bytes | change | worst file | losers | streams rebuilt |")
    print("|---|---|---|---:|---:|---:|---:|---|---:|---:|")
    for split in ("dev", "holdout"):
        for lv in levels:
            for arm in arms:
                sel = [r for r in rows if r["split"] == split and r["level"] == lv and r["arm"] == arm and (split, r["file"], lv) in base]
                if not sel: continue
                b = sum(base[(split, r["file"], lv)] for r in sel); a = sum(int(r["frame_bytes"]) for r in sel)
                worst = max(sel, key=lambda r: int(r["frame_bytes"]) / base[(split, r["file"], lv)])
                wv = int(worst["frame_bytes"]) / base[(split, worst["file"], lv)] - 1
                losers = sum(1 for r in sel if int(r["frame_bytes"]) > base[(split, r["file"], lv)])
                reb = sum(int(r["rebuilt"] or 0) for r in sel)
                print(f"| {split} | {lv} | {arm} | {len(sel)} | {b:,} | {a:,} | {100 * (a / b - 1):+.2f}% | {worst['file']} {100 * wv:+.2f}% | {losers} | {reb:,} |")

if __name__ == "__main__":
    if len(sys.argv) >= 5 and sys.argv[1] == "run": run(sys.argv[2:])
    elif len(sys.argv) == 3 and sys.argv[1] == "report": report(sys.argv[2:])
    else: sys.exit(__doc__)
