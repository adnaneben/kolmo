"""Verify the committed evidence without generating fixtures or calling the codecs."""
# SPDX-License-Identifier: Apache-2.0
import json
from pathlib import Path

from audit import admission, digest, effects

D = Path(__file__).resolve().parent
E = D / "evidence"


def load(path):
    return json.loads(path.read_bytes())


def main():
    if not __debug__:
        raise RuntimeError("assertions required")
    manifest = D / "SHA256SUMS"
    assert all(not p.is_symlink() for p in D.rglob("*"))
    files = sorted(p for p in D.rglob("*") if p.is_file() and p != manifest and "__pycache__" not in p.parts)
    assert "".join(f"{digest(p)}  {p.relative_to(D).as_posix()}\n" for p in files) == manifest.read_text()
    record = D / "ADMISSION.json"
    assert digest(record) == "ae72bf1da0c55f6417c01d59f7dc6a8e51e0788d60b7c61b8dea08d80f08f339"
    permit = load(record)
    assert permit["independent_authorized_invocations"] == 0
    assert all(digest(D / k) == v for k, v in permit["code"].items())
    assert all(digest(E / k) == v for k, v in permit["stock_receipts"].items())
    builds = load(E / "builds.json")
    assert builds["libraries"] == permit["libraries"]
    earlier_lock = D.parent / "phase4i8store/LOCK.json"
    assert digest(earlier_lock) == builds["previous_lock_sha256"]
    assert all(builds["libraries"][k] == v for k, v in load(earlier_lock)["libraries"].items())

    stock = admission(E)
    assert stock == load(E / "stock-score.json") and stock["activation"] and not stock["blockers"]
    assert stock["eligible_rows"] == permit["eligible_rows"] and len(stock["eligible_rows"]) == 4
    assert stock["qualifying_independent_families"] == permit["quorum_families"] == ["packed-samples", "paginated-remap"]
    assert stock["stock_emitted_cells"] == 112 and stock["below_floor_refusals"] == 3
    result = effects(E, stock)
    assert result == load(E / "candidate-score.json") and not result["diagnostic_pass"]
    assert result["cells"] == permit["max_candidate_encoder_calls"] == 24
    assert not result["defects"] and not result["failures"] and result["paired_winning_families"] == ["paginated-remap"]
    assert all(a["stock"] == 134928 and a["candidate"] == 127760 for a in result["totals"].values())
    print(f"Verified {len(files)} digests, 112 stock/observer cells, three floor refusals and 24 candidate cells.")
    print("Activation passed on two independent families. The diagnostic failed the separate two-family paid-win rule.")


if __name__ == "__main__":
    main()
