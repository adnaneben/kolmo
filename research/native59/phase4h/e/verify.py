"""Read-only E4h1 evidence checks. Optional argument checks a new replay too."""
import csv
from hashlib import sha256
import json
from pathlib import Path
import sys

root = Path(__file__).resolve().parent
if not __debug__:
    raise SystemExit("checks require assertions")


def verify(dirpath):
    for key, rows in [("screen", "screen.jsonl"), ("oracle", "oracle.csv")]:
        record = json.loads((dirpath / (key+".json")).read_text())
        current = sha256((dirpath/rows).read_bytes()).hexdigest()
        assert record["rows_sha256"] == current
        assert (dirpath/rows).read_bytes() == (root/rows).read_bytes()
        assert record["work_bytes"] == 4194332 and record["seed"] == 0xe40a
        for name in ("build.sh", "e.c", "ref.py", "probe.c", "san.c", "check.py"):
            assert sha256((root/name).read_bytes()).hexdigest() == record["source"][name]
        if key == "screen":
            assert record["mutation"] == dict(legal_changed=74, legal_unchanged=2, refused=284)

    totals = {}
    rows = list(map(json.loads, (dirpath/"screen.jsonl").read_text().splitlines()))
    assert len(rows) == 105
    for row in rows:
        arm = row["arm"]
        billed = row["stored_or_payload"]
        if row["accepted"]:
            assert 0 < billed < row["n"]
            assert row["input"] == row["restored"] == row["scalar"]
            assert len(row["payload"]) == 64
            assert sum(row["bits"].values()) == 8*billed
        else:
            assert billed == row["n"] and "payload" not in row
        cells = totals.setdefault(arm, {})
        assert row["case"] not in cells
        cells[row["case"]] = billed
    assert {arm:sum(c.values()) for arm,c in totals.items()} == {
        "default":672274, "plain":681968, "local":942819,
        "once":680877, "once_plain":687437}
    assert all(v.keys() == totals["default"].keys() for v in totals.values())
    oracle = list(csv.DictReader((dirpath/"oracle.csv").read_text().splitlines()))
    assert len(oracle) == 2174
    for group, total in (("fixed",4278), ("pilot",3439)):
        diff = [int(r[group+"_E"])-int(r[group+"_exact"]) for r in oracle]
        assert sum(diff) == total and min(diff) == 0 and max(diff) == 16
        assert oracle[diff.index(16)]["word"] == "000111111001101"
    gap = list(csv.DictReader((root/"gap.csv").read_text().splitlines()))
    assert len(gap) == len(oracle)
    for g, o in zip(gap, oracle):
        forced, left = int(g["mandatory_gap"]), int(g["remaining_gap"])
        assert g["word"] == o["word"] and min(forced, left) >= 0
        assert forced + left == int(o["fixed_E"]) - int(o["fixed_exact"])
    assert sum(int(g["mandatory_gap"]) for g in gap) == 3756
    print("E4h1 data checks passed", dirpath)


verify(root)
if len(sys.argv)>1:
    verify(Path(sys.argv[1]))
