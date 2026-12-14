#!/usr/bin/env python3
"""Gate sweep of the PDF route (plan type 12, tflag 15): sizes only, one thread, one process at a time.

usage: python3 benchmark/pdf/sweep.py run    KOLMO_PDFTUNE CORPUS OUT.tsv [--levels -5,-9,-U] [--gates 4096,1024,256,64] [--arms ...]
       python3 benchmark/pdf/sweep.py report OUT.tsv [CORPUS]
       python3 benchmark/pdf/sweep.py selftest

KOLMO_PDFTUNE is build/kolmo-pdftune (make build/kolmo-pdftune): the stock command line whose PDF route reads
KOLMO_PDF_GATE (bytes, or "off": the frame main writes), KOLMO_PDF_TRIAL (0: no keep-smaller), KOLMO_PDF_KINDS (settings
mask) and prints its stream statistics with KOLMO_PDF_STATS. CORPUS has dev/ and holdout/ with *.pdf.
An arm is a gate and letters: GATEn (no per-stream trial), GATE alone or GATEa (trial for every stream), GATEh (trial
for contents of 64 KiB and more); d: default zlib strategy only; z: exact zlib settings only; r: zlib settings and
reconstruction; no kind letter: those and Type 1 fonts; j: also JPEG streams (levels 8, 9 and U) and LZW streams;
f: also the font transform; g: with the JPEG and LZW lanes' own gates (JPEG at ultra only, on streams with a restart
interval; LZW from level 8), so GATEnfg is what the library's coders do. Since the timing verdicts the library
routes only behind the rebuild switch KOLMO_T_REBUILD (the command line: -Ue or KOLMO_REBUILD=1; in this build KOLMO_PDF_MODES
stands for it too), then at
ultra only, PDFs of 64 KiB and more of the kinds it pays on; the sweep turns those gates off (KOLMO_PDF_MODES,
KOLMO_PDF_FORCE) to measure every level and file. The whole-file keep-smaller is off in these runs (KOLMO_PDF_NOGUARD), so a
row's frame is the raw trial. The report prints both totals: "raw" sums the trials as written (a loser counted at its
larger size), "guarded" sums the smaller of the arm and "off" per file, which is what the library writes (its own
comparison, core/compress.c, keeps the ordinary frame when that is smaller). Only "guarded" stands for the route.
Wrapper controls: a file named .pdf with no "%PDF-" in its first 1024 bytes (WRAPPERS below, or found by
`report OUT.tsv CORPUS`) is not a PDF to the route, so it measures the ordinary fallback; it is reported in its own
row group (split "holdout-wrapper"), never in the native PDF totals.
`python3 benchmark/pdf/sweep.py selftest` checks the accounting on a mixed win/loss table (make check runs it).
Every frame is decoded and compared with its input. Rows are appended, and finished rows are skipped, so a run resumes.
No timing: nothing here measures speed."""
import hashlib, os, subprocess, sys, tempfile

COLS = ["split", "file", "bytes", "level", "arm", "frame_bytes", "streams", "matched", "default", "filtered", "huffman", "rle",
        "fixed", "stored", "rebuilt", "deflate", "inflated", "layout", "reflated", "type1", "diff", "jpeg", "jpeg_in", "jpeg_out", "lzw", "fonts", "font_in", "font_out"]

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
                    for k in ("KOLMO_PDF_TRIAL", "KOLMO_PDF_KINDS", "KOLMO_PDF_UNGATED"): env.pop(k, None)
                    gate = "off" if arm == "off" else arm.rstrip("andhzrjfg"); env["KOLMO_PDF_GATE"] = gate; env["KOLMO_PDF_TRIAL"] = "1"
                    env["KOLMO_PDF_NOGUARD"] = "1"; env["KOLMO_PDF_MODES"] = "0x3C"; env["KOLMO_PDF_FORCE"] = "1"   # the switch, every level, every PDF: behind its switch the library routes at ultra only and by kind
                    sfx = arm[len(gate):]
                    if "n" in sfx: env["KOLMO_PDF_TRIAL"] = "0"
                    if "h" in sfx: env["KOLMO_PDF_TRIAL"] = "65536"
                    if "d" in sfx: env["KOLMO_PDF_KINDS"] = "1"
                    if "z" in sfx: env["KOLMO_PDF_KINDS"] = "63"
                    if "r" in sfx: env["KOLMO_PDF_KINDS"] = "127"
                    if "j" in sfx: env["KOLMO_PDF_KINDS"] = "1023"
                    if "g" not in sfx: env["KOLMO_PDF_UNGATED"] = "1"   # g: the JPEG and LZW lanes' own gates (JPEG at ultra on streams with a restart interval, LZW from level 8), as the library ships
                    if not set("dzrjf") & set(sfx): env["KOLMO_PDF_KINDS"] = "255"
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

# Wrapper controls of the PDF corpus ($V/pdf/corpus): name -> SHA-256. d18_cups_letter.pdf is gzip (magic 1f 8b) around
# a PDF 1.7 file: the route never sees "%PDF-", so it writes the ordinary frame (Codex, issue #57, 2026-12-13).
WRAPPERS = {"d18_cups_letter.pdf": "3c880b40af04136247ca84dd720fc91783e0b4a26031ec54408449c9514ffe7b"}

def load(path):
    rows = [dict(zip(COLS, ln.split("\t"))) for ln in open(path).read().splitlines()[1:]]
    return rows

def is_wrapper(corpus, split, name):
    if name in WRAPPERS: return True
    if not corpus: return False
    p = os.path.join(corpus, split, name)
    return os.path.exists(p) and b"%PDF-" not in open(p, "rb").read(1024)

def totals(rows, base):
    """raw: the trials summed as written; guarded: per file the smaller of the trial and the ordinary frame (what the
    library writes). Returns (main, raw, guarded, losers, worst row, worst change)."""
    key = lambda r: (r["split"], r["file"], r["level"])
    b = sum(base[key(r)] for r in rows)
    raw = sum(int(r["frame_bytes"]) for r in rows)
    guarded = sum(min(int(r["frame_bytes"]), base[key(r)]) for r in rows)
    losers = sum(1 for r in rows if int(r["frame_bytes"]) > base[key(r)])
    worst = max(rows, key=lambda r: int(r["frame_bytes"]) / base[key(r)])
    wv = int(worst["frame_bytes"]) / base[key(worst)] - 1
    return b, raw, guarded, losers, worst, wv

def report(argv):
    rows = load(argv[0]); corpus = argv[1] if len(argv) > 1 else None
    for r in rows:   # wrapper controls get their own split
        if is_wrapper(corpus, r["split"], r["file"]): r["split"] += "-wrapper"
    base = {(r["split"], r["file"], r["level"]): int(r["frame_bytes"]) for r in rows if r["arm"] == "off"}
    arms, levels, splits = [], [], []
    for r in rows:
        if r["arm"] != "off" and r["arm"] not in arms: arms.append(r["arm"])
        if r["level"] not in levels: levels.append(r["level"])
        if r["split"] not in splits: splits.append(r["split"])
    print("raw: the trials summed as written (no whole-file guard); guarded: per file the smaller of the trial and the "
          "ordinary frame, as the library writes.")
    print("| split | level | arm | files | main bytes | raw bytes | raw change | guarded bytes | guarded change | worst file (raw) | losers (fall back) | streams rebuilt |")
    print("|---|---|---|---:|---:|---:|---:|---:|---:|---|---:|---:|")
    for split in sorted(splits, key=lambda s: (not s.startswith("dev"), s)):
        for lv in levels:
            for arm in arms:
                sel = [r for r in rows if r["split"] == split and r["level"] == lv and r["arm"] == arm and (split, r["file"], lv) in base]
                if not sel: continue
                b, a, g, losers, worst, wv = totals(sel, base)
                reb = sum(int(r["rebuilt"] or 0) for r in sel)
                print(f"| {split} | {lv} | {arm} | {len(sel)} | {b:,} | {a:,} | {100 * (a / b - 1):+.2f}% | {g:,} | {100 * (g / b - 1):+.2f}% | "
                      f"{worst['file']} {100 * wv:+.2f}% | {losers} | {reb:,} |")

def selftest():
    """A mixed win/loss table: the raw total counts the loser at its trial size, the guarded total at its ordinary size."""
    def row(f, arm, z): return {"split": "dev", "file": f, "level": "-U", "arm": arm, "frame_bytes": str(z), "rebuilt": "1"}
    rows = [row("win.pdf", "off", 1000), row("win.pdf", "1024nfg", 600),
            row("loss.pdf", "off", 4916), row("loss.pdf", "1024nfg", 5388),
            row("tie.pdf", "off", 700), row("tie.pdf", "1024nfg", 700)]
    base = {(r["split"], r["file"], r["level"]): int(r["frame_bytes"]) for r in rows if r["arm"] == "off"}
    b, a, g, losers, worst, wv = totals([r for r in rows if r["arm"] != "off"], base)
    assert (b, a, g, losers) == (6616, 6688, 6216, 1), (b, a, g, losers)
    assert worst["file"] == "loss.pdf" and abs(wv - (5388 / 4916 - 1)) < 1e-12
    assert is_wrapper(None, "holdout", "d18_cups_letter.pdf") and not is_wrapper(None, "holdout", "NAFv2.pdf")
    print("sweep.py selftest: ok")

if __name__ == "__main__":
    if len(sys.argv) >= 5 and sys.argv[1] == "run": run(sys.argv[2:])
    elif len(sys.argv) in (3, 4) and sys.argv[1] == "report": report(sys.argv[2:])
    elif len(sys.argv) == 2 and sys.argv[1] == "selftest": selftest()
    else: sys.exit(__doc__)
