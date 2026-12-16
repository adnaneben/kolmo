"""Validate B evidence at rest or compare it to a fresh build's replay."""
# Added 2026-12-16 (review: -O-unsafe asserts). Results committed earlier were produced
# without this line, which only refuses python -O / PYTHONOPTIMIZE.
if not __debug__:
    raise SystemExit('research/native59/phase4i/b/verify.py: refusing python -O; its checks are assert statements')
import csv
import hashlib
import json
from pathlib import Path
import sys

from cases import payloads, words

ROOT = Path(__file__).resolve().parent
OUT = Path(sys.argv[1]).resolve() if len(sys.argv) > 1 else ROOT
assert OUT.is_dir() and __debug__


def sha(data):
    return hashlib.sha256(data).hexdigest()


def summary():
    assert sha((OUT/"oracle.csv").read_bytes()) == (
        "58502894fb05e76297b887376a49e1895e954e7f356e580ea1af93bbc9d78659")
    assert sha((OUT/"payload.jsonl").read_bytes()) == (
        "76f6a565b91f86b145beb6127a0bfc348313bd13137fb70add222dcb1bc9286a")
    report = json.loads((OUT/"build.json").read_bytes())
    for name, digest in report["source"].items():
        assert sha((ROOT/name).read_bytes()) == digest
    work = report["work_bytes"]
    assert work["E1"]-work["E0"] == 393216
    assert work["E2"]-work["E0"] == 524288
    for depth in (1, 8):
        san = json.loads((OUT/f"san{depth}.json").read_bytes())
        assert san["index.c"]["summary"].startswith(f"depth={depth} starts=196622 ")
        assert "accepted=" in san[f"fault{depth}.c"]["summary"]
    results = {}
    with (OUT/"oracle.csv").open(newline="") as f:
        records = csv.DictReader(f)
        for group, p in words():
            for name in ("fixed", "pilot0", "sparse"):
                row = next(records)
                assert row["word"] == "".join(map(str, p))
                assert row["objective"] == name and row["group"] == group
                exact = int(row["exact"])
                bounds = [int(row["r"+str(d)]) for d in (0, 1, 8)]
                costs = [int(row[a]) for a in ("E0", "E1", "E2")]
                assert 0 <= exact <= bounds[2] <= bounds[1] <= bounds[0]
                for arm, bound, cost in zip(("E0", "E1", "E2"), bounds, costs):
                    assert bound <= cost
                    key = ("prior" if group == "prior" else "fresh", name, arm)
                    values = results.setdefault(key, [0]*9)
                    add = [1, exact, bound-exact, cost-bound, cost,
                           int(cost < costs[0]), int(cost == costs[0]), int(cost > costs[0])]
                    values[:-1] = [a+b for a, b in zip(values, add)]
                    values[-1] = max(values[-1], cost-exact)
        assert next(records, None) is None
    print("group objective arm count exact forced remaining actual better equal worse max_regret")
    for key, value in results.items():
        print(*key, *value)
    print("case E0 E1 E2")
    totals = [0]*3
    with (OUT/"payload.jsonl").open() as f:
        for case, p in payloads():
            costs = []
            for j, arm in enumerate(("E0", "E1", "E2")):
                row = json.loads(next(f))
                assert row["case"] == case and row["arm"] == arm
                assert row["input"] == sha(p) and row["n"] == len(p)
                size = row["charged"]
                assert sum(row["bits"].values()) == 8*size
                if row["accepted"]:
                    assert size < len(p) and row["restored"] == sha(p)
                    assert len(bytes.fromhex(row["payload"])) == 32
                else:
                    assert size == len(p)
                costs.append(size)
                totals[j] += size
            print(case, *costs)
        assert next(f, None) is None
    print("total", *totals)
    if OUT != ROOT:
        for file in ("oracle.csv", "payload.jsonl"):
            assert (OUT/file).read_bytes() == (ROOT/file).read_bytes()
        for depth in (1, 8):
            name = f"san{depth}.json"
            recorded = json.loads((ROOT/name).read_bytes())
            replay = json.loads((OUT/name).read_bytes())
            assert {k: v["summary"] for k, v in replay.items()} == {
                k: v["summary"] for k, v in recorded.items()}


if __name__ == "__main__":
    summary()
