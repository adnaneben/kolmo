"""Evaluate the preregistered gate and paid effects from receipts alone."""
# SPDX-License-Identifier: Apache-2.0
import hashlib
import json

from recipes import catalog

MEMORY = 1 << 30
ERR_MEMORY = -12
STOCK_ARMS = {"M-clean": (7, 8, 9), "R-clean": (7, 8, 9), "A-stock": (8,)}
CANDIDATE_ARMS = ("S-clean", "S-trace")
TEAMS = (1, 4, 10)
WRAPPER = "policy_zero no_reentry preset_8 size_min size_max rebuild_off".split()
JOB = ("outer_armed source_is_outer length_is_outer single_segment single_block plain_segment "
       "buffer_input buffer_output initial_lzma internal_level_1 columns_off").split()
BLOCK = ("job_armed body_called body_bwt body_input_raw body_input_full final_bwt no_net_bwt_body "
         "no_metadata no_transform_flag final_input_raw final_input_full plain_or_word_plan no_mp3 "
         "no_image no_audio estimate_under_ceiling estimate_under_reservation allowance_at_least_16 "
         "decode_cap_explicit decode_need_under_cap").split()
FACTS = ("raw plan body_codec body_input body_output final_codec final_input final_body metadata "
         "transform_flag stock_store reservation estimate slot allowance decode_cap decode_need").split()


def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def identifier(key, arm, level, team=1, memory=MEMORY):
    return f"{key}/{arm}/{level}/{team}/{memory}"


def load_receipts(directory, stage):
    def read(path):
        out = {}
        for line in path.read_text().splitlines():
            row = json.loads(line)
            assert row["id"] not in out, row["id"]
            out[row["id"]] = row
        return out

    rows = read(directory / f"{stage}.jsonl")
    attempts = read(directory / f"{stage}-attempts.jsonl")
    assert rows.keys() == attempts.keys()
    return rows


def audited_shape(row, item, code, level, team=1, memory=MEMORY):
    key, family, n, seed, quorum = item
    assert row["id"] == identifier(key, code, level, team, memory)
    assert (row["key"], row["family"], row["n"], row["seed"], row["quorum"]) == (key, family, n, seed, quorum)
    assert (row["arm"], row["level"], row["team"], row["memory"]) == (code, level, team, memory)
    assert row["output_cap"] == 2 * n + 4096
    assert len(row["input_sha256"]) == 64 and int(row["input_sha256"], 16) >= 0
    if memory < MEMORY:
        assert row["status"] == ERR_MEMORY and "wire" not in row
        return
    assert 0 < row["bytes"] == row["status"] <= row["output_cap"] and 0 < row["declared"] <= memory
    assert 32 + 16 * len(row["layout"]) + sum(e["comp"] for e in row["layout"]) == row["bytes"]
    assert sum(e["raw"] for e in row["layout"]) == n


def check_reads(row, arms):
    return (set(row["reads"]) == set(arms) and
            all(value == {"status": row["n"], "sha256": row["input_sha256"]} for value in row["reads"].values()))


def admission(directory):
    rows = load_receipts(directory, "stock")
    remaining = set(rows)
    observed = []
    blockers = []
    digests = set()
    eligible = []
    families = set()
    for item in catalog():
        key, family, n, _, quorum = item
        recorded = {}
        for arm, levels in STOCK_ARMS.items():
            for level in levels:
                code = identifier(key, arm, level)
                row = rows[code]
                remaining.remove(code)
                audited_shape(row, item, arm, level)
                if not check_reads(row, ("M-clean", "R-clean")):
                    blockers.append([code, "stock readback", row["reads"]])
                recorded[arm, level] = row
        src = recorded["M-clean", 8]["input_sha256"]
        assert src not in digests and all(row["input_sha256"] == src for row in recorded.values())
        digests.add(src)
        base = recorded["M-clean", 8]
        a = recorded["A-stock", 8]
        if a["wire"] != base["wire"]:
            blockers.append([a["id"], "observer changed stock output"])
        trace = a["trace"]
        calls = trace["blocks"]
        assert set(trace["wrapper"]) == set(WRAPPER)
        assert trace["wrapper"] == dict(zip(WRAPPER, (1, 1, 1, int(n >= 4096), int(n < 65536), 1)))
        job = trace["job"]
        wrapper_fail = [name for name in WRAPPER if not trace["wrapper"][name]]
        job_fail = []
        if job is None:
            assert not calls
        else:
            assert set(job) == set(JOB) and all(v in (0, 1) for v in job.values())
            assert job["outer_armed"] == job["source_is_outer"] == job["length_is_outer"] == int(not wrapper_fail)
            assert len(calls) == len(base["layout"])
            job_fail = [name for name in JOB if not job[name]]
        stored = [i for i, b in enumerate(base["layout"]) if b["codec"] == 0]
        gates = []
        for index, call in enumerate(calls):
            b, fact = call["tests"], call["facts"]
            assert set(b) == set(BLOCK) and all(v in (0, 1) for v in b.values())
            assert set(fact) == set(FACTS)
            assert b["job_armed"] == int(not job_fail)
            assert fact["raw"] == base["layout"][index]["raw"]
            assert bool(fact["stock_store"]) == (index in stored)
            assert bool(fact["stock_store"]) == (fact["final_body"] == 0 or fact["final_body"] + fact["metadata"] >= fact["raw"])
            checks = {"body_called": fact["body_codec"] >= 0, "body_bwt": fact["body_codec"] == 18,
                      "body_input_full": fact["body_input"] == fact["raw"], "final_bwt": fact["final_codec"] == 18,
                      "no_net_bwt_body": fact["final_body"] == 0 or fact["final_body"] >= fact["raw"],
                      "no_metadata": fact["metadata"] == 0, "no_transform_flag": fact["transform_flag"] == 0,
                      "final_input_full": fact["final_input"] == fact["raw"], "plain_or_word_plan": fact["plan"] in (0, 8),
                      "estimate_under_ceiling": fact["estimate"] <= (5 << 20),
                      "estimate_under_reservation": fact["estimate"] <= fact["reservation"],
                      "allowance_at_least_16": fact["allowance"] >= 16, "decode_cap_explicit": fact["decode_cap"] != 0,
                      "decode_need_under_cap": fact["decode_need"] <= fact["decode_cap"]}
            assert all(b[k] == test for k, test in checks.items())
            expected_allowance = max(0, fact["raw"] - (fact["raw"] + 101) // 50)
            assert fact["allowance"] == min(fact["slot"], expected_allowance)
            gates.append([name for name in BLOCK if not b[name]])
        qualified = not wrapper_fail and job is not None and not job_fail and stored == [0] and gates == [[]]
        if qualified:
            eligible.append(key)
            if quorum:
                families.add(family)
        observed.append({"key": key, "family": family, "n": n, "counts_toward_quorum": quorum,
                         "input_sha256": src, "stock_store_blocks": stored, "observed_blocks": len(calls),
                         "wrapper_failed": wrapper_fail, "job_reached": job is not None,
                         "job_failed": job_fail, "failed_block_predicates": gates, "eligible": qualified})

    for code in STOCK_ARMS:
        item = catalog()[0]
        name = identifier(item[0], code, 8, memory=MEMORY - 1)
        remaining.remove(name)
        row = rows[name]
        audited_shape(row, item, code, 8, memory=MEMORY - 1)
        if code == "A-stock":
            assert row["trace"]["job"] is None and row["trace"]["blocks"] == []
    assert not remaining
    return {"activation": len(families) >= 2 and not blockers, "qualifying_independent_families": sorted(families),
            "eligible_rows": eligible, "stock_emitted_cells": len(rows) - 3, "below_floor_refusals": 3,
            "blockers": blockers, "observations": observed}


def effects(directory, admitted):
    assert admitted["activation"]
    stock = load_receipts(directory, "stock")
    candidate = load_receipts(directory, "candidate")
    remaining = set(candidate)
    findings = []
    defects = []
    good = {"M": set(), "R": set()}
    for item in catalog():
        key, family, _, _, quorum = item
        if key not in admitted["eligible_rows"]:
            continue
        observer = stock[identifier(key, "A-stock", 8)]
        observed = observer["trace"]["blocks"][0]["facts"]
        winner = None
        for team in TEAMS:
            pair = []
            for arm in CANDIDATE_ARMS:
                code = identifier(key, arm, 8, team)
                remaining.remove(code)
                row = candidate[code]
                audited_shape(row, item, arm, 8, team)
                assert row["input_sha256"] == observer["input_sha256"]
                if not check_reads(row, ("M-clean", "R-clean", "S-clean")):
                    defects.append([code, "candidate readback", row["reads"]])
                stats = row["stats"]
                expected = {"attempted": 1, "raw": observed["raw"], "bwt_size": observed["final_body"],
                            "allowance": observed["allowance"], "memory": observed["estimate"]}
                if not all(stats[name] == value for name, value in expected.items()):
                    defects.append([code, "observer disagrees with exact candidate", stats, expected])
                if stats["selected"]:
                    assert row["layout"] == [{"raw": row["n"], "comp": stats["coded"] + 4, "codec": 24, "flag": 0}]
                    assert stats["coded"] <= stats["allowance"] and row["bytes"] * 100 <= observer["bytes"] * 98
                    if arm == "S-clean":
                        assert set(row["negative"]) == {"M-clean", "R-clean", "S-clean"}
                        if any(rc >= 0 for reader in row["negative"].values() for rc in reader.values()):
                            defects.append([code, "negative decoder check", row["negative"]])
                elif row["wire"] != observer["wire"]:
                    defects.append([code, "changed STORE escape"])
                pair.append(row)
            if not (pair[0]["wire"] == pair[1]["wire"] and pair[0]["stats"] == pair[1]["stats"]):
                defects.append([key, team, "clean/trace parity"])
            if winner is None:
                winner = pair[0]
            elif pair[0]["wire"] != winner["wire"]:
                defects.append([key, team, "team parity"])

        n7, n9 = (stock[identifier(key, "M-clean", l)]["bytes"] for l in (7, 9))
        for arm in ("M", "R"):
            before = [stock[identifier(key, arm + "-clean", l)]["bytes"] for l in (7, 8, 9)]
            after = [n7, winner["bytes"], n9]
            old = [max(0, b - a) for a, b in zip(before, before[1:])]
            new = [max(0, b - a) for a, b in zip(after, after[1:])]
            if quorum and winner["stats"]["selected"] and after[1] * 100 <= before[1] * 98:
                good[arm].add(family)
            findings.append({"key": key, "family": family, "control": arm, "bytes_7_8_9": before,
                             "candidate_7_8_9": after, "before_inversions": old, "after_inversions": new,
                             "worsened": any(b > a for a, b in zip(old, new)), "delta": after[1] - before[1],
                             "selected": bool(winner["stats"]["selected"])})
    assert not remaining
    totals = {}
    for arm in good:
        subset = [r for r in findings if r["control"] == arm]
        b = sum(r["bytes_7_8_9"][1] for r in subset)
        s = sum(r["candidate_7_8_9"][1] for r in subset)
        leave = {family: sum(r["delta"] for r in subset if r["family"] != family)
                 for family in sorted({r["family"] for r in subset})}
        totals[arm] = {"stock": b, "candidate": s, "ratio": s / b, "worst_delta": max(r["delta"] for r in subset),
                       "without_family_delta": leave}
    paired = sorted(good["M"] & good["R"])
    failed = [x for x in findings if x["worsened"] or x["delta"] > 0]
    return {"diagnostic_pass": not defects and not failed and len(paired) >= 2 and all(x["ratio"] < 1 for x in totals.values()),
            "paired_winning_families": paired, "failures": failed, "defects": defects, "cells": len(candidate),
            "totals": totals, "effects": findings}
