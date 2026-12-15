"""Two-stage untimed driver. Candidate binaries are loaded only after admission."""
# SPDX-License-Identifier: Apache-2.0
import argparse
import ctypes as ct
import hashlib
import json
import os
import sys
from pathlib import Path

from audit import CANDIDATE_ARMS, MEMORY, STOCK_ARMS, TEAMS, admission, digest, identifier
from recipes import catalog, make

D = Path(__file__).resolve().parent
sys.path.insert(0, str(D.parent / "phase4i"))
from lab import buf, load, readbuf, unpack  # noqa: E402


def sha(data):
    return hashlib.sha256(data).hexdigest()


def trace(lib):
    get_name, get_value, count = lib.l8_eligibility_key, lib.l8_eligibility_value, lib.l8_eligibility_count
    get_name.argtypes, get_name.restype = (ct.c_uint, ct.c_uint), ct.c_char_p
    get_value.argtypes, get_value.restype = (ct.c_uint, ct.c_uint, ct.c_uint), ct.c_int64
    count.argtypes, count.restype = (ct.c_uint,), ct.c_uint

    def fields(group, ordinal):
        values = {}
        index = 0
        while (name := get_name(group, index)) is not None:
            value = get_value(group, ordinal, index)
            assert value != -(1 << 63)
            values[name.decode()] = value
            index += 1
        return values

    assert count(0) == 1 and count(1) <= 1 and count(2) == count(3) <= 128
    return {"wrapper": fields(0, 0), "job": fields(1, 0) if count(1) else None,
            "blocks": [{"tests": fields(2, i), "facts": fields(3, i)} for i in range(count(2))]}


def bytes_at(frame, start, width):
    return int.from_bytes(frame[start:start + width], "little")


def layout(frame, n):
    assert frame[:4] == b"CZN1" and bytes_at(frame, 12, 8) == n
    blocks = bytes_at(frame, 20, 4)
    assert 32 + blocks * 16 <= len(frame)
    result = [{"raw": bytes_at(frame, k, 4), "comp": bytes_at(frame, k + 4, 4),
               "codec": frame[k + 12], "flag": frame[k + 13]} for k in range(32, 32 + blocks * 16, 16)]
    assert sum(x["raw"] for x in result) == n and 32 + blocks * 16 + sum(x["comp"] for x in result) == len(frame)
    return result


def negatives(readers, frame, n, declared):
    tampered = bytearray(frame)
    tampered[40] ^= 1
    cases = (("truncation", frame[:-1], n, declared), ("short_output", frame, n - 1, declared),
             ("checksum", bytes(tampered), n, declared), ("short_memory", frame, n, declared - 1))
    return {arm: {name: unpack(reader, wire, out, 1, cap)[0] for name, wire, out, cap in cases}
            for arm, reader in readers.items()}


def one(libs, item, source, arm, level, team, memory):
    key, family, n, seed, quorum = item
    lib = libs[arm]
    ceiling = 2 * n + 4096
    out = buf(ceiling)
    result = lib.i4_encode(source, n, out, ceiling, level, team, memory, 0, 0)
    row = {"id": identifier(key, arm, level, team, memory), "key": key, "family": family, "quorum": quorum,
           "n": n, "seed": seed, "input_sha256": sha(source), "arm": arm, "level": level, "team": team,
           "memory": memory, "output_cap": ceiling, "status": result}
    if arm == "A-stock":
        row["trace"] = trace(lib)
    if arm in CANDIDATE_ARMS:
        stat = lib.l8_store_stat
        stat.argtypes, stat.restype = (ct.c_uint,), ct.c_uint64
        fields = "attempted raw bwt_size allowance coded memory selected".split()
        row["stats"] = {key: stat(i) for i, key in enumerate(fields)}
    if result <= 0:
        return row

    frame = readbuf(out, result)
    assert lib.i4_size(frame, result) == result
    declared = lib.i4_decl(frame, result)
    readers = {name: libs[name] for name in ("M-clean", "R-clean", "S-clean") if name in libs}
    reads = {}
    for name, decoder in readers.items():
        status, raw = unpack(decoder, frame, n, team, memory)
        reads[name] = {"status": status, "sha256": sha(raw) if status == n else None}
    row.update(bytes=result, wire=sha(frame), declared=declared, layout=layout(frame, n), reads=reads)
    if arm == "S-clean" and row["stats"]["selected"]:
        row["negative"] = negatives(readers, frame, n, declared)
    return row


def verified_admission(scratch):
    path = D / "ADMISSION.json"
    if not path.is_file() or digest(path) != os.environ.get("KOLMO_ELIG_ADMISSION"):
        raise SystemExit("The candidate pass requires the committed admission record digest")
    permit = json.loads(path.read_bytes())
    assert permit["status"] == "one candidate pass on recorded eligible rows"
    for relative, expected in permit["code"].items():
        assert digest(D / relative) == expected, relative
    for name, expected in permit["stock_receipts"].items():
        assert digest(scratch / name) == expected, name
    verified = admission(scratch)
    assert verified["activation"] and permit["eligible_rows"] == verified["eligible_rows"]
    assert permit["quorum_families"] == verified["qualifying_independent_families"]
    assert len(permit["quorum_families"]) >= 2
    return {x["key"]: x["input_sha256"] for x in verified["observations"] if x["eligible"]}


def schedule(stage, index):
    if stage == "stock":
        settings = [(arm, level, 1, MEMORY) for arm, levels in STOCK_ARMS.items() for level in levels]
        if index == 0:
            settings += [(arm, 8, 1, MEMORY - 1) for arm in STOCK_ARMS]
        return settings
    return [(arm, 8, team, MEMORY) for arm in CANDIDATE_ARMS for team in TEAMS]


def append(handle, row):
    handle.write(json.dumps(row, sort_keys=True, separators=(",", ":")) + "\n")
    handle.flush()
    os.fsync(handle.fileno())


def recorded(path):
    entries = [json.loads(x)["id"] for x in path.read_text().splitlines()] if path.exists() else []
    assert len(entries) == len(set(entries))
    return set(entries)


def run(stage, scratch):
    allowed = verified_admission(scratch) if stage == "candidate" else None
    manifest = json.loads((scratch / "builds.json").read_bytes())
    names = STOCK_ARMS if stage == "stock" else ("M-clean", "R-clean", *CANDIDATE_ARMS)
    libs = {}
    for name in names:
        path = scratch / "lib" / name
        assert digest(path) == manifest["libraries"][name], name
        libs[name] = load(path)

    rows = scratch / f"{stage}.jsonl"
    attempts = scratch / f"{stage}-attempts.jsonl"
    done = recorded(rows)
    begun = recorded(attempts)
    if done != begun:
        raise SystemExit(f"Unresolved begun cells: {sorted(begun - done)}")
    with rows.open("a") as receipt, attempts.open("a") as marker:
        for index, item in enumerate(catalog()):
            key, _, n, seed, _ = item
            if allowed is not None and key not in allowed:
                continue
            source = make(key, n, seed)
            assert len(source) == n, (key, len(source), n)
            if allowed is not None:
                assert sha(source) == allowed[key], key
            for arm, level, team, memory in schedule(stage, index):
                token = identifier(key, arm, level, team, memory)
                if token in done:
                    continue
                append(marker, {"id": token})
                append(receipt, one(libs, item, source, arm, level, team, memory))
            print(key, "recorded", flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    cli = argparse.ArgumentParser()
    cli.add_argument("stage", choices=("stock", "candidate"))
    cli.add_argument("scratch", type=Path)
    cfg = cli.parse_args()
    run(cfg.stage, cfg.scratch.resolve())
