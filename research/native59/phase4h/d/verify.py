# SPDX-License-Identifier: Apache-2.0
"""Check archived evidence without invoking any codec, or check a replay."""
import csv
import json
import sys
from pathlib import Path

from study import LAB, arms, generate, sha


def table(file):
    rows = {}
    for row in csv.DictReader(file.open()):
        key = row["family"], row["arm"]
        assert key not in rows
        rows[key] = row
    return rows


def verify(scratch=None):
    if not __debug__:
        raise ValueError("assertions required")
    meta = json.loads((LAB/"wave.json").read_text())
    for name, digest in meta["sources"].items():
        assert sha(Path(name).read_bytes()) == digest, name
    assert sha((LAB/"wave.csv").read_bytes()) == meta["csv"]
    second = json.loads((LAB/"d2.json").read_text())
    for name in ("d2.py", "d2.csv"):
        assert sha((LAB/name).read_bytes()) == second[name]
    if scratch:
        for name in ("wave/wave.csv", "second/d2.csv", "audit.log"):
            assert (scratch/name).read_bytes() == (LAB/Path(name).name).read_bytes(), name
        for name in ("d.c", "d_lab.c", "d2ref.py"):
            assert sha((scratch/"second"/name).read_bytes()) == second[name]
    rows = table(LAB/"wave.csv")
    assert len(rows) == meta["rows"] == 216
    later = table(LAB/"d2.csv")
    assert len(later)==8
    rows.update(later)
    dataset = dict(generate())
    names = [p[0] for p in arms()] + ["D2"]
    assert set(rows)=={(f,a) for f in dataset for a in names}
    for (f,a),r in rows.items():
        assert r["input_sha"] == r["restored_sha"] == sha(dataset[f])
        n = len(dataset[f])
        assert int(r["raw"]) == n
        assert sum(int(r[x]) for x in ("header","payload","final")) == int(r["wire"] or 0)
        assert min(n,int(r["wire"] or n)) == int(r["price"])
        assert (r["status"]=="coded") == bool(int(r["actual_dec_steps"]))
        if a in ("compact","sparse"):
            assert r["trial_wire_sha"] == rows[f,"H"]["trial_wire_sha"]
        if r["status"]=="coded":
            bits = sum(float(r[k]) for k in ("h_bit","match_bit","high_bit","low_bit",
                                               "termination_and_error_bit"))
            assert abs(bits-8*(int(r["wire"])-int(r["header"]))) < 0.00001

    def total(a, key="price"):
        return sum(int(rows[f,a][key]) for f in dataset)
    assert [total(a) for a in ("H","compact","sparse","D","D2")] == \
        [112102,112102,112102,119590,113944]
    assert [total(a,"actual_dec_steps") for a in ("H","D","D2")] == [1639160,327743,327743]
    print("D verified", len(rows), "rows", sum(map(len,dataset.values())), "raw B")


if __name__ == "__main__":
    verify(Path(sys.argv[1]) if len(sys.argv)>1 else None)
