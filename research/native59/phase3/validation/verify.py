#!/usr/bin/env python3
"""Verify recorded tables offline. No builds, queue access or timed operations."""
import csv
import hashlib
from pathlib import Path

here = Path(__file__).resolve().parent


def require(ok, subject):
    if not ok:
        raise ValueError(subject)


def table(path):
    with (here / path).open(newline="") as f:
        return list(csv.DictReader(f, delimiter="\t"))


def check_counts(name, pairs, expected):
    deltas = [n - ref for ref, n in pairs]
    counts = (sum(r for r, _ in pairs), sum(n for _, n in pairs),
              sum(d < 0 for d in deltas), sum(d > 0 for d in deltas), deltas.count(0))
    require(counts == expected, (name, counts))
    print(name, *counts)


replay = (here / "replay.txt").read_text()
require(replay.count("4844 trials, modes 5f, filters 0f, hash 77b99701") == 2, "replay")
frozen = table("frozen.tsv")
by_input = {r["input"]: r for r in frozen}
require(len(frozen) == len(by_input) == 39, "frozen cases")
for filename, expected in (
    ("results.tsv", (517254, 496895, 15, 0, 15)),
    ("scale.tsv", (2723202, 2412663, 6, 2, 1)),
):
    digest = hashlib.sha256((here.parent / filename).read_bytes()).hexdigest()
    require(replay.count(digest) == 2, filename)
    pairs = []
    for r in table("../" + filename):
        f = by_input.pop(r["input"])
        require(r["fnv"] == f["fnv"] and r.get("adaptive_frame", r["adaptive"]) == f["frame"]
                and r.get("adaptive_mode", r.get("mode")) == f["mode"], r["input"])
        if "auto_enc" in r:
            require((r["auto_enc"], r["auto_dec"]) == (f["enc_arena"], f["dec_arena"]), r["input"])
        require(all(int(v) > 0 for k, v in f.items() if k.endswith("_rss")), r["input"])
        pairs.append((int(r["c18"]), min(int(r["n"]), int(f["frame"]))))
    check_counts(filename, pairs, expected)
require(not by_input, "unused inputs")

cases = (here / "inputs.txt").read_text().splitlines()
cross = table("cross.tsv")
require(len(set(cases)) == len(cases) == 12 and len(cross) == 60, "repository cases")
baseline = {}
for name, expected in (
    ("adaptive", (292779, 298061, 3, 8, 1)),
    ("mixed", (292779, 298061, 3, 8, 1)),
    ("fast", (292779, 304507, 2, 9, 1)),
    ("split", (292779, 298553, 3, 8, 1)),
    ("sampled", (292779, 298681, 3, 8, 1)),
):
    rows = [r for r in cross if r["variant"] == name]
    require([r["input"] for r in rows] == cases, name)
    require(sum(int(r["n"]) for r in rows) == 781225, name)
    pairs = []
    for r in rows:
        n, rc, frame = (int(r[k]) for k in ("n", "c18_rc", "frame_bytes"))
        identity = (r["sha256"], n, rc)
        require(baseline.setdefault(r["input"], identity) == identity, r["input"])
        require(rc == -3 or rc > 0, r["input"])
        ref = min(n, rc) if rc > 0 else n
        candidate = min(n, frame)
        require((ref, candidate, candidate - ref) ==
                tuple(int(r[k]) for k in ("c18", "candidate", "delta")), r["input"])
        pairs.append((ref, candidate))
    check_counts(name, pairs, expected)

cells = table("window2-cells.tsv")
original = (here / "window2-cells.tsv").read_bytes().replace(b'\t""\n', b'\t\n')
require(hashlib.sha256(original).hexdigest() ==
        "9485bc50d84081cefdcfb113e178a93f824edc38feeb0f923a90adc2a4749346", "window 2 digest")
require(len(cells) == 46 and sum(bool(c["flags"]) for c in cells) == 40, "window 2 flags")
require(sum(int(c["nrows"]) for c in cells) == 552 and
        all(c["restored_ok"] == "True" for c in cells), "window 2 restoration")
print("Phase 2 only: 552 restored, 40/46 cells flagged")
