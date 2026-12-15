# SPDX-License-Identifier: Apache-2.0
"""Check all supplementary rows and reproduce totals without running any codec."""
from collections import Counter
from hashlib import sha256
import json
from pathlib import Path
import sys

from cases import ladder, diagnostic
from exact import exact


def sha(x):
    return sha256(x).hexdigest()


def lines(path):
    return [json.loads(line) for line in path.read_text().splitlines()]


def verify(d):
    assert __debug__
    root = Path(__file__).resolve().parent
    expected = {'ladder.jsonl': '5dc8c53043c4bfca2c7d02b8585017752ef4cf42d27e091998b95f0e70341856', 'rows.jsonl': 'e3c395d35f0c572b0934c746dd8f9f2c53b16ee92b60fccc830161448480003d'}
    for name, digest in expected.items():
        assert sha((d/name).read_bytes()) == digest, name
    builds = json.loads((d/"build.json").read_text())
    for name, digest in builds["scripts"].items():
        path = {"ref.py":root.parents[2]/"phase4h"/"e"/name,
                "independent.py":root.parent/"f"/name}.get(name, root/name)
        assert sha(path.read_bytes()) == digest, name
    src = ["64fb402151f07ced18ef4e57a0183bb1e432bce2d4bb9531d1306bab7bca90f9",
           "8305ac01025c4e28c686b10d8c32d7faeb4856828a756e0f687ae0e7ee5e10d0"]
    arms = ["E0","E1","E2"]
    for i, arm in enumerate(arms):
        assert len(builds[arm]) == 2
        for v in builds[arm]:
            assert v["source"] == src[int(i > 0)] and len(bytes.fromhex(v["binary"])) == 32
            if i:
                assert f"-DI4B_DEPTH={1 if i == 1 else 8}" in v["flags"]
    cert = lines(d/"ladder.jsonl")
    witnesses = dict(ladder())
    assert len(cert) == len(witnesses) == 12
    lower = {}
    for row, (key, raw) in zip(cert, witnesses.items()):
        plan = dict(case=key, source=sha(raw), **exact(raw, int(key[-1])))
        assert row == json.loads(json.dumps(plan)), key
        lower[key] = row["charged"]
    inputs = {**witnesses, **dict(diagnostic())}
    rows = lines(d/"rows.jsonl")
    assert len(rows) == len(inputs)*3 == 72
    table = {}
    for row, (key, arm) in zip(rows, ((k, a) for k in inputs for a in arms)):
        n = len(inputs[key])
        assert (row["case"],row["arm"]) == (key,arm) and (key,arm) not in table
        assert (row["n"], row["source"]) == (n, sha(inputs[key]))
        assert row["cap"] == 2*n+4096 and row["portable_same"] is True
        assert row["oracle"] == lower.get(key) and row["charged"] >= lower.get(key, 0)
        w = [4194332, 4587548, 4718620][arms.index(arm)]
        assert row["work"] == w, (row["work"], w)
        table[key,arm] = row
        if row["accepted"] is False:
            assert row["payload"] is None and row["charged"] == n and not row["epochs"]
            assert not any(k in row for k in ("wire", "restored", "scalar", "independent", "bits"))
            continue
        assert row["accepted"] is True
        z = row["payload"]
        assert 8 < z == row["charged"] < n
        assert row["source"] == row["scalar"] == row["restored"] == row["independent"]
        assert len(bytes.fromhex(row["wire"])) == 32
        bits = row["bits"]
        assert min(bits.values()) >= 0 and sum(bits.values()) == 8*z and bits["frame"] == 64
        assert 0 <= row["period_depth"] <= row["scalar_depth"] < n
        assert len(row["epochs"]) == (n+65535)//65536
        charged = dropped = 8
        total = 0
        for idx, e in enumerate(row["epochs"]):
            assert idx*65536 == e["base"]
            span = min(n-e["base"],65536)
            charged += e["size"]
            if e["mode"] == 4:
                assert e["size"] == span+1
                dropped += span+1
                continue
            assert 0 <= e["mode"] <= 3 and 0 < e["size"] < span
            total += e["pairs"]
            assert len(e["samples"]) == min(3, e["pairs"])
            for s in e["samples"]:
                assert e["base"] <= s["at"] <= e["base"]+span-2
                assert 1 <= s["distance"] <= min(65535,s["at"])
                assert s["saving"] == min(n-z, s["changed_epoch"]-e["size"])
            dropped += e["no_pairs"]
        assert charged == z and min(n,dropped) == row["drop_pairs"]
        assert total == row["counts"].get("new_pair", 0)
        assert arm != "E0" or total == 0
    results = {}
    for group, names in (("ladder", witnesses), ("diagnostic", dict(diagnostic()))):
        results[group] = {}
        for arm in arms:
            cohort = [table[k,arm] for k in names]
            deltas = {k:table[k,arm]["charged"]-table[k,"E0"]["charged"] for k in names}
            samples = [s["saving"] for row in cohort for e in row["epochs"]
                       for s in e.get("samples",())]
            results[group][arm] = dict(
                charged=sum(x["charged"] for x in cohort),
                accepts=sum(x["accepted"] for x in cohort),
                declined=[x["case"] for x in cohort if not x["accepted"]],
                raw=sum(x["n"] for x in cohort),
                exact_gap=sum(x["charged"]-x["oracle"] for x in cohort) if group=="ladder" else None,
                counts=dict(sum((Counter(x.get("counts",{})) for x in cohort), Counter())),
                delta=deltas, saving=sum(x.get("drop_pairs",x["charged"])-x["charged"] for x in cohort),
                positive=sum(s>0 for s in samples), neutral=samples.count(0),
                negative=sum(s<0 for s in samples))
    print(json.dumps(results,indent=2,sort_keys=True))


if __name__ == "__main__":
    verify(Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent)
