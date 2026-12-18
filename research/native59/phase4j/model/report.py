#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""report.py: tables for the PJM model probe from measure.sh results.

WHAT: reads RESDIR/TAG.PRESET.tsv (measure.sh), the bench rows of the performance programme (codec 18 and bzip3
      on the same files) and ref-bsc-noprefilter.tsv (bsc without its long-repeat prefilter), and prints, for one
      preset, bytes per family and in total against each reference, with the model stage's encode and decode
      instructions per input byte (byte-weighted means). The four already-compressed or tiny panel files are left
      out (the zip, the mp3, the gif, the 478-byte font), as the lane's task says.
WHO:  Claude, 2026-12-17, lane D of the native codec performance programme. New file.

Usage: report.py RESDIR PRESET [TAG] [-f] [-m]
       -f  also one row per file      -m  markdown tables
       TAG may be A+B: files measured under B replace those of A (b32+b127: whole-file blocks where they differ)
Note on the references: codec 18 was measured as a whole codec with one 128 MiB block and its long-repeat prefilter;
bzip3 is the "bzip3-b128" row where the bench has one, else "bzip3". The model probe has no frame: its bytes are
the model stream only (the frame adds a few bytes per block for the primary row and lengths).
"""
import collections
import os
import sys

BENCH = os.environ.get("PJ_BENCH", os.path.expanduser("~/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench"))
HERE = os.path.dirname(os.path.abspath(__file__))
SKIP = {"corpus-grp3.bzip2.zip", "real-brew-test.mp3", "p07_ectl_search_loupe@2x.giflib.gif",
        "pdf_337e58bc_digital_govt_architecture_2022.12.cff"}


def panel():
    out = []
    for part in ("quick", "rest"):
        for line in open(f"{BENCH}/panel-{part}.tsv"):
            fam, kind, n, path = line.rstrip("\n").split("\t")
            out.append((fam, kind, int(n), os.path.basename(path)))
    return out


def bench_rows(codec):
    d = {}
    for part in ("quick", "rest"):
        for line in open(f"{BENCH}/rows-{part}.tsv"):
            f = line.rstrip("\n").split("\t")
            if f[3] == codec and f[6] == "ok":
                d[os.path.basename(f[2])] = int(f[5])
    return d


def bsc_rows():
    big, b32 = {}, {}
    for line in open(f"{HERE}/ref-bsc-noprefilter.tsv"):
        if line.startswith("#"):
            continue
        name, a, b = line.rstrip("\n").split("\t")
        big[name] = int(a)
        b32[name] = int(b)
    return big, b32


def load_one(res, tag, preset):
    per = collections.defaultdict(lambda: [0, 0, 0, 0.0, 0.0])
    for line in open(f"{res}/{tag}.{preset}.tsv"):
        f = line.rstrip("\n").split("\t")
        if len(f) > 7:
            sys.exit(f"round trip failed in {res}/{tag}.{preset}.tsv: {f[0]}")
        name = f[0].rsplit(".b", 1)[0]
        n = int(f[1])
        t = per[name]
        t[0] += n
        t[1] += int(f[3])
        t[2] += int(f[4])
        t[3] += float(f[5]) * n
        t[4] += float(f[6]) * n
    return per


def load(res, tag, preset):
    """TAG may be A+B: the files measured under B replace the same files of A (b32+b127 = whole-file blocks for
    the three files larger than 32 MiB, 32 MiB results for the rest, which are single blocks anyway)."""
    per = {}
    for part in tag.split("+"):
        per.update(load_one(res, part, preset))
    return per


def pct(a, b):
    return f"{100 * (a / b - 1):+.2f}%"


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("-")]
    if len(args) < 2:
        sys.exit(__doc__)
    res, preset = args[0], args[1]
    tag = args[2] if len(args) > 2 else "b32"
    per_file = "-f" in sys.argv
    md = "-m" in sys.argv
    per = load(res, tag, preset)
    c18 = bench_rows("c18")
    bz = bench_rows("bzip3")
    bz.update(bench_rows("bzip3-b128"))
    bsc_big, bsc_32 = bsc_rows()
    head = ["family", "file", "n", "runs/n", "pjm bytes", "codec 18", "vs c18", "vs bsc -b128e2p", "vs bsc -b32e2p",
            "vs bzip3", "enc i/B", "dec i/B"]
    rows = []
    fam_t = collections.defaultdict(lambda: [0] * 8)
    tot = [0] * 8
    for fam, kind, n, name in panel():
        if name in SKIP or name not in per:
            continue
        t = per[name]
        if t[0] != n:
            sys.exit(f"{name}: measured {t[0]} bytes, panel says {n}")
        if per_file:
            rows.append([fam, name[:40], str(n), f"{t[1] / t[0]:.2f}", str(t[2]), str(c18[name]), pct(t[2], c18[name]),
                         pct(t[2], bsc_big[name]), pct(t[2], bsc_32[name]), pct(t[2], bz[name]),
                         f"{t[3] / t[0]:.0f}", f"{t[4] / t[0]:.0f}"])
        for acc in (fam_t[fam], tot):
            acc[0] += t[0]; acc[1] += t[2]; acc[2] += c18[name]; acc[3] += bsc_big[name]; acc[4] += bsc_32[name]
            acc[5] += bz[name]; acc[6] += t[3]; acc[7] += t[4]
    for fam, t in sorted(fam_t.items()) + [("TOTAL", tot)]:
        rows.append([fam, "(all)", str(t[0]), "", str(t[1]), str(t[2]), pct(t[1], t[2]), pct(t[1], t[3]), pct(t[1], t[4]),
                     pct(t[1], t[5]), f"{t[6] / t[0]:.0f}", f"{t[7] / t[0]:.0f}"])
    if md:
        print("| " + " | ".join(head) + " |")
        print("|" + "|".join("---" if i < 2 else "---:" for i in range(len(head))) + "|")
        for r in rows:
            print("| " + " | ".join(r) + " |")
    else:
        width = [max(len(head[i]), max(len(r[i]) for r in rows)) for i in range(len(head))]
        for r in [head] + rows:
            print("  ".join(r[i].ljust(width[i]) if i < 2 else r[i].rjust(width[i]) for i in range(len(head))))
    print(f"\npreset {preset}, blocks {tag}: {tot[1]} bytes; codec 18 {tot[2]}; bsc -b128e2p {tot[3]}; "
          f"bsc -b32e2p {tot[4]}; bzip3 {tot[5]}")


main()
