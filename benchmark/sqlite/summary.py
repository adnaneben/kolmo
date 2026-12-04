#!/usr/bin/env python3
"""Totals of the SQLite corpus rows (measure.py): per split, per tool and setting, bytes and ratio against main.

    python3 -I benchmark/sqlite/summary.py ROWS.jsonl [ROWS.jsonl ...]

Leader rows (paq8px, cmix) cover only the files they were run on; their totals are given with main and the route
build on the same files.
"""
import json, sys
from collections import defaultdict

rows = [json.loads(l) for p in sys.argv[1:] for l in open(p)]
failed = [(r["file"], r["tool"]) for r in rows if r["size"] is None]   # a leader that aborted on a file
rows = [r for r in rows if r["size"] is not None]
size = {(r["file"], r["tool"], r["setting"]): r for r in rows}
files = {}
for r in rows:
    files[r["file"]] = (r["split"], r["n"])
arms = sorted({(r["tool"], r["setting"]) for r in rows})
for split in ("dev", "holdout"):
    fs = sorted(f for f, (s, _) in files.items() if s == split)
    print(f"\n{split}: {len(fs)} files, {sum(files[f][1] for f in fs):,} bytes")
    print(f"{'tool':10} {'setting':12} {'files':>5} {'bytes':>13} {'main same':>13} {'vs main':>8}")
    for tool, st in arms:
        have = [f for f in fs if (f, tool, st) in size]
        if not have:
            continue
        tot = sum(size[(f, tool, st)]["size"] for f in have)
        ref_st = st if st in ("-3", "-5", "-9", "-U") else "-9"
        ref = [size[(f, "main", ref_st)]["size"] for f in have if (f, "main", ref_st) in size]
        rt = sum(ref) if len(ref) == len(have) else 0
        print(f"{tool:10} {st:12} {len(have):5} {tot:13,} {rt:13,} {tot / rt if rt else 0:8.3f}")
bad = [r for r in rows if r.get("roundtrip") is False]
print(f"\nround-trip failures: {len(bad)}; leader runs that failed: {failed}")
worst = []
for (f, tool, st), r in size.items():
    if tool not in ("main", "xz", "zstd", "brotli", "paq8px", "cmix") and (f, "main", st) in size:
        worst.append((r["size"] / size[(f, "main", st)]["size"], f, tool, st))
worst.sort()
print("largest route / main ratios:", [(round(a, 4), f, st) for a, f, t, st in worst[-6:]])
