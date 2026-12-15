# SPDX-License-Identifier: Apache-2.0
"""Recompute all aggregate claims from rows, offline and without C builds."""
from collections import Counter
from fractions import Fraction
from hashlib import sha256
import json
from pathlib import Path
import re
import sys

from cases import cases

ARMS = ("i4c", "step", "h4j")


def verify(folder):
    if not __debug__:
        raise RuntimeError("assertions required")
    actual = [json.loads(line) for line in (folder/"rows.jsonl").read_text().splitlines()]
    build = json.loads((folder/"build.json").read_text())
    assert len(actual)==15 and build["primary_digests_checked"]==13
    assert build["binary_strings"] == 8190
    assert build["nonmodal"] == [[65,518,648,1042],[66,519,649,1040]]
    expected = list(cases())
    assert len(actual)==len(expected)
    for (case,group,x),r in zip(expected,actual):
        assert (case,group,len(x)) == (r["case"],r["group"],r["n"])
        assert sha256(x).hexdigest() == r["raw_sha256"]
        for arm in ARMS:
            t = r[arm]
            z = t["z"]
            assert 0 <= z < len(x)
            assert t["restored_sha256"]==r["raw_sha256"]
            assert re.fullmatch("[0-9a-f]{64}",t["wire_sha256"])
            assert t["status"] == ("accepted" if z else "decline")
            if z:
                assert re.fullmatch("[0-9a-f]{64}",t["body_sha256"])
                assert t["paid"] == z + (9 if arm=="h4j" else 0)
                if arm != "h4j":
                    assert t["body_sha256"] == t["wire_sha256"]
            else:
                assert t["paid"] == len(x)+10 and t["body_sha256"] is None
            if arm!="h4j":
                assert t["optimum"] == 10+sum(c[0] for c in t["lanes"])
                assert len(t["lanes"]) == t["width"] <= 32
                assert z == (t["optimum"] if t["optimum"] < len(x) else 0)
                if arm=="step":
                    assert all(c[1] not in (2,3) for c in t["lanes"])
        assert r["i4c"]["paid"] <= r["step"]["paid"]

    def total(rows,a):
        return sum(r[a]["paid"] for r in rows)
    def compare(a):
        groups = sorted({r["group"] for r in actual})
        assert len(groups)==8
        group_ratio = []
        for g in groups:
            rows = [r for r in actual if r["group"]==g]
            group_ratio.append(Fraction(total(rows,"i4c"),total(rows,a)))
        shared = [r for r in actual if r["i4c"]["z"] and r[a]["z"]]
        differences = {r["case"]:r["i4c"]["paid"]-r[a]["paid"] for r in actual}
        changes = list(differences.values())
        return dict(delta=sum(changes),win=sum(x<0 for x in changes),
                    tie=changes.count(0),loss=sum(x>0 for x in changes),
                    equal_group_ratio=round(float(sum(group_ratio)/len(groups)),8),
                    worst=max(differences,key=differences.get),
                    deltas=differences,
                    common=dict(n=len(shared),full=total(shared,"i4c"),
                                control=total(shared,a)),
                    reject=sum(changes)>=0 or any(
                        200*r["i4c"]["paid"] >= 201*r[a]["paid"] for r in actual))
    report = dict(raw=sum(r["n"] for r in actual),
                  paid={a:total(actual,a) for a in ARMS},
                  declines={a:sum(not r[a]["z"] for r in actual) for a in ARMS},
                  selected={a:dict(Counter(str(c[1]) for r in actual if r[a]["z"]
                             for c in r[a]["lanes"])) for a in ARMS[:2]},
                  effects={a:compare(a) for a in ARMS[1:]})
    return json.dumps(report,indent=2,sort_keys=True)+"\n"


if __name__=="__main__":
    loc = Path(sys.argv[1]) if len(sys.argv)>1 else Path(__file__).resolve().parent
    summary = verify(loc)
    if (loc/"summary.json").exists():
        assert summary == (loc/"summary.json").read_text()
    print(summary,end="")
