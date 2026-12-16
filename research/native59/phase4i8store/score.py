"""Offline evidence audit. Imports the catalog without generating inputs or loading codecs."""
# SPDX-License-Identifier: Apache-2.0
import argparse
import json
import random
from pathlib import Path

from recipes import catalog

MEM = 1 << 30
ERR_MEMORY = -12  # src/kolmo.h in both pinned stock products
ARMS = ("M-clean", "R-clean", "S-clean", "S-trace")
READERS = set(ARMS[:3])
SETTINGS = ((7, 1), (8, 1), (9, 1), (8, 4), (8, 10))


def records(path):
    result = {}
    for line in path.read_text().splitlines():
        row = json.loads(line)
        assert row["id"] not in result, row["id"]
        result[row["id"]] = row
    return result


def audit(directory, split):
    cells = records(directory / f"{split}.jsonl")
    attempts = records(directory / f"{split}-attempts.jsonl")
    assert cells.keys() == attempts.keys()
    missing_check = set(cells)
    expected = catalog()[split]
    defects = []
    restored = 0
    short = 0
    attempted = 0
    attempted_raw = 0
    attempted_bwt_output = 0
    selected = 0
    up_to = 0
    source_digests = set()
    effects = []

    def collect(key, arm, level, team=1, memory=MEM):
        identifier = f"{key}/{arm}/{level}/{team}/{memory}"
        missing_check.remove(identifier)
        return cells[identifier]

    for index, (key, family, n, seed, primary) in enumerate(expected):
        requested = [(l, t, MEM) for l, t in SETTINGS]
        if index == 0:
            requested.append((8, 1, MEM - 1))
        source = None
        main = {}
        candidate = {}
        release = {}
        for level, team, memory in requested:
            arms = [collect(key, arm, level, team, memory) for arm in ARMS]
            for arm, row in zip(ARMS, arms):
                assert (row["key"], row["family"], row["n"], row["seed"], row["primary"]) == (key, family, n, seed, primary)
                assert (row["arm"], row["level"], row["team"], row["memory"]) == (arm, level, team, memory)
                source = source or row["source"]
                assert row["source"] == source and len(source) == 64 and int(source, 16) >= 0
                assert row["output_cap"] == 2 * n + 4096
                if memory != MEM:
                    assert row["status"] == ERR_MEMORY and not row["stats"]["attempted"]
                    short += 1
                    continue
                if row["status"] <= 0:
                    raise ValueError(f"Unexpected encoder failure, unscored: {row['id']} = {row['status']}")
                assert row["bytes"] == row["status"] <= row["output_cap"] and 0 < row["declared"] <= memory
                assert row["bytes"] == 32 + 16 * len(row["layout"]) + sum(block[1] for block in row["layout"])
                assert set(row["reads"]) == READERS
                if all(x == {"digest": source, "status": n} for x in row["reads"].values()):
                    restored += 1
                else:
                    defects.append([row["id"], "reader", row["reads"]])

            if memory != MEM:
                continue
            m, r, s, trace = arms
            assert s["wire"] == trace["wire"] and s["stats"] == trace["stats"]
            stats = s["stats"]
            if stats["attempted"]:
                assert level == 8 and 4096 <= n < 65536 and stats["attempted"] == 1
                assert stats["raw"] == n
                assert stats["bwt_size"] == 0 or n <= stats["bwt_size"] <= n * 2 + 4096
                assert stats["memory"] == (4 << 20) + 12 * (1 << (n - 1).bit_length()) <= (5 << 20)
                assert any(call["codec"] == "18" and call["raw"] == n and call["size"] == stats["bwt_size"]
                           for call in trace["calls"])
                assert m["layout"] == [[n, n + 4, 0, 0, "00000000"]] and m["bytes"] == n + 52
                assert 16 <= stats["allowance"] <= n - (n + 101) // 50
                assert bool(stats["selected"]) == (0 < stats["coded"] <= stats["allowance"])
                if team == 1:
                    attempted += 1
                    attempted_raw += n
                    attempted_bwt_output += stats["bwt_size"]
                    up_to = max(up_to, stats["memory"])
            else:
                assert not any(stats.values())

            if stats["selected"]:
                assert stats["attempted"] and s["layout"] == [[n, stats["coded"] + 4, 24, 0, "00000000"]]
                assert s["bytes"] * 100 <= m["bytes"] * 98
                assert set(s["safety"]) == READERS
                if any(rc >= 0 for reads in s["safety"].values() for rc in reads.values()):
                    defects.append([s["id"], "negative decoder check", s["safety"]])
                selected += team == 1
            elif s["wire"] != m["wire"]:
                defects.append([s["id"], "changed bypass"])
            main[level, team], release[level, team], candidate[level, team] = m, r, s

        assert source not in source_digests
        source_digests.add(source)
        for panel in (main, release, candidate):
            assert len({panel[8, t]["wire"] for t in (1, 4, 10)}) == 1

        for label, comparator in (("M", main), ("R", release)):
            prior = [comparator[level, 1]["bytes"] for level in (7, 8, 9)]
            after = [candidate[level, 1]["bytes"] for level in (7, 8, 9)]
            old_inv = [max(0, prior[j + 1] - prior[j]) for j in (0, 1)]
            new_inv = [max(0, after[j + 1] - after[j]) for j in (0, 1)]
            effects.append({"key": key, "family": family, "control": label, "primary": primary,
                            "bytes_7_8_9": {"stock": prior, "candidate": after}, "delta": after[1] - prior[1],
                            "store": main[8, 1]["layout"][0][2] == 0 and len(main[8, 1]["layout"]) == 1,
                            "routed": bool(candidate[8, 1]["stats"]["selected"]),
                            "qualifying_win": bool(candidate[8, 1]["stats"]["selected"]) and 100 * after[1] <= 98 * prior[1],
                            "before_inversions_78_89": old_inv, "after_inversions_78_89": new_inv,
                            "worsened_inversion": any(a > b for a, b in zip(new_inv, old_inv))})

    assert not missing_check
    totals = {}
    for name in ("M", "R"):
        rows = [x for x in effects if x["control"] == name and x["primary"]]
        assert len(rows) == len({x["family"] for x in rows})
        pair = [(x["bytes_7_8_9"]["stock"][1], x["bytes_7_8_9"]["candidate"][1]) for x in rows]
        b, s = map(sum, zip(*pair))
        rng = random.Random(760815)
        boot = []
        for _ in range(5000):
            stock, overlay = map(sum, zip(*(rng.choice(pair) for _ in pair)))
            boot.append(overlay / stock)
        boot.sort()
        totals[name] = {"stock": b, "candidate": s, "saved": b - s, "ratio": s / b,
                        "wins_ties_losses": [sum((y - x) * k > 0 for x, y in pair) if k else
                                              sum(x == y for x, y in pair) for k in (-1, 0, 1)],
                        "worst_delta": max(x["delta"] for x in effects if x["control"] == name),
                        "without_each_family": {x["family"]: (s - a[1]) / (b - a[0]) for x, a in zip(rows, pair)},
                        "mean_family_ratio": sum(y / x for x, y in pair) / len(pair), "ratio_ci95": [boot[125], boot[4875]]}

    paired = sorted({x["family"] for x in effects if x["control"] == "M" and x["primary"] and x["qualifying_win"]} &
                    {x["family"] for x in effects if x["control"] == "R" and x["primary"] and x["qualifying_win"]})
    growth = [x for x in effects if x["delta"] > 0]
    inversions = [x for x in effects if x["worsened_inversion"]]
    verdict = (not defects and not growth and not inversions and len(paired) >= 2 and
               all(x["saved"] > 0 for x in totals.values()))
    return {"split": split, "advance": verdict, "size_totals": totals, "paired_winning_families": paired,
            "emitted_cells": len(cells) - short, "restored_by_all": restored, "below_floor_refusals": short,
            "attempted_t1": attempted, "selected_t1": selected, "attempted_input_bytes_t1": attempted_raw,
            "discarded_bwt_output_bytes_t1": attempted_bwt_output, "max_attempt_estimate": up_to,
            "defects": defects, "growth": growth, "inversions": inversions, "effects": effects}


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    cli = argparse.ArgumentParser()
    cli.add_argument("split", choices=("dev", "fresh"))
    cli.add_argument("evidence", type=Path)
    opts = cli.parse_args()
    print(json.dumps(audit(opts.evidence, opts.split), indent=2, sort_keys=True))
