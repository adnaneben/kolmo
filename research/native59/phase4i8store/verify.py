"""Audit locked evidence and regenerate both decisions in memory."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json
from pathlib import Path

from score import audit

D = Path(__file__).resolve().parent
E = D / "evidence"


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def load(path):
    return json.loads(path.read_bytes())


def main():
    if not __debug__:
        raise RuntimeError("assertions required")
    manifest = D / "SHA256SUMS"
    paths = sorted(p for p in D.rglob("*") if p.is_file() and p != manifest and "__pycache__" not in p.parts)
    assert all(not p.is_symlink() for p in D.rglob("*"))
    observed = "".join(f"{digest(p)}  {p.relative_to(D).as_posix()}\n" for p in paths)
    assert observed == manifest.read_text()

    lock = load(D / "LOCK.json")
    assert digest(D / "LOCK.json") == "c588b9ee8c1001c2a7a85c254c85fcd3baf2f3683cdde875db19d4eef28e4b49"
    assert lock["independent_authorized"] == 0
    for name, expected in lock["code"].items():
        assert digest(D / name) == expected, name
    builds = load(E / "builds.json")
    binaries = {f"{a}-clean": s for a, s in builds["baseline"].items()}
    binaries.update({f"S-{a}": x["sha"] for a, x in builds["overlay"].items()})
    assert lock["libraries"] == binaries and lock["pins"] == builds["pins"]

    dev = audit(E, "dev")
    fresh = audit(E, "fresh")
    assert dev == load(E / "dev-score.json") and fresh == load(E / "fresh-score.json")
    assert dev["advance"] and not fresh["advance"]
    assert dev["emitted_cells"] == dev["restored_by_all"] == 280
    assert fresh["emitted_cells"] == fresh["restored_by_all"] == lock["max_primary_calls"] == 160
    assert dev["below_floor_refusals"] == fresh["below_floor_refusals"] == lock["additional_short_cap_calls"] == 4
    assert not fresh["attempted_t1"] and not fresh["paired_winning_families"]
    assert not any(x["growth"] or x["inversions"] or x["defects"] for x in (dev, fresh))
    print(f"Verified {len(paths)} digests, the committed lock, 440 restored rows, eight floor refusals and fresh rejection.")


if __name__ == "__main__":
    main()
