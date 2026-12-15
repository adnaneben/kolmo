"""Untimed native experiment. Offline review uses score.py, never this driver."""
# SPDX-License-Identifier: Apache-2.0
import argparse
import ctypes
import hashlib
import json
import os
import sys
from pathlib import Path

from recipes import catalog, development, fresh

D = Path(__file__).resolve().parent
sys.path.insert(0, str(D.parent / "phase4i"))
from lab import buf, load, readbuf, taps, unpack  # noqa: E402

MEMORY = 1 << 30
SETTINGS = ((7, 1), (8, 1), (9, 1), (8, 4), (8, 10))
ARMS = ("M-clean", "R-clean", "S-clean", "S-trace")
FIELDS = ("attempted", "raw", "bwt_size", "allowance", "coded", "memory", "selected")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def locked(scratch):
    filename = D / "LOCK.json"
    if not filename.is_file() or sha(filename.read_bytes()) != os.environ.get("KOLMO_STORE_LOCK"):
        raise SystemExit("Fresh study requires the committed lock and its exact digest")
    lock = json.loads(filename.read_bytes())
    assert lock["settings"] == list(map(list, SETTINGS)) and lock["memory"] == MEMORY
    assert lock["decision"] == "one fresh STORE fallback evaluation"
    for root, files in ((D, lock["code"]), (scratch / "lib", lock["libraries"])):
        for name, expected in files.items():
            assert sha((root / name).read_bytes()) == expected, name


def stock_layout(frame, n):
    assert frame[:4] == b"CZN1" and int.from_bytes(frame[12:20], "little") == n
    blocks = int.from_bytes(frame[20:24], "little")
    offset = 32 + blocks * 16
    layout = []
    for i in range(blocks):
        entry = 32 + 16 * i
        raw = int.from_bytes(frame[entry:entry + 4], "little")
        size = int.from_bytes(frame[entry + 4:entry + 8], "little")
        assert size >= 4 and offset + size <= len(frame)
        layout.append([raw, size, frame[entry + 12], frame[entry + 13], frame[offset:offset + 4].hex()])
        offset += size
    assert offset == len(frame) and sum(x[0] for x in layout) == n
    return layout


def one_output(lib, source, preset, team, memory):
    limit = 2 * len(source) + 4096
    dest = buf(limit)
    status = lib.i4_encode(source, len(source), dest, limit, preset, team, memory, 0, 0)
    return status, readbuf(dest, status) if status > 0 else b""


def read_all(libs, frame, source, team):
    statuses = {}
    for name in ("M-clean", "R-clean", "S-clean"):
        rc, restored = unpack(libs[name], frame, len(source), team, MEMORY)
        statuses[name] = {"status": rc, "digest": sha(restored) if rc == len(source) else None}
    return statuses


def safety(libs, frame, n, declared, team):
    bad_index = bytearray(frame)
    bad_index[40] ^= 1
    cases = (("short_input", frame[:-1], n, declared),
             ("short_output", frame, n - 1, declared),
             ("checksum", bytes(bad_index), n, declared),
             ("cap_minus_one", frame, n, declared - 1))
    return {arm: {name: unpack(libs[arm], coded, out, team, cap)[0]
                  for name, coded, out, cap in cases}
            for arm in ("M-clean", "R-clean", "S-clean")}


def record(libs, condition, source, arm, preset, team, memory):
    lib = libs[arm]
    rc, output = one_output(lib, source, preset, team, memory)
    counters = dict.fromkeys(FIELDS, 0)
    if arm.startswith("S-"):
        stat = lib.l8_store_stat
        stat.argtypes = [ctypes.c_uint]
        stat.restype = ctypes.c_uint64
        counters = {k: stat(i) for i, k in enumerate(FIELDS)}
    calls, workers = taps(lib) if arm == "S-trace" else ([], None)
    row = dict(condition, arm=arm, level=preset, team=team, memory=memory,
               output_cap=2 * len(source) + 4096, status=rc, stats=counters, calls=calls, workers=workers)
    if rc <= 0:
        return row
    assert lib.i4_size(output, len(output)) == len(output)
    n = len(source)
    declare = lib.i4_decl(output, len(output))
    row.update(wire=sha(output), bytes=len(output), declared=declare,
               layout=stock_layout(output, n), reads=read_all(libs, output, source, team))
    if counters["selected"] and arm == "S-clean":
        row["safety"] = safety(libs, output, n, declare, team)
    return row


def append(stream, item):
    stream.write(json.dumps(item, sort_keys=True, separators=(",", ":")) + "\n")
    stream.flush()
    os.fsync(stream.fileno())


def run(split, scratch):
    if split == "fresh":
        locked(scratch)
    expected = json.loads((scratch / "builds.json").read_text())
    for a in ARMS:
        path = scratch / "lib" / a
        pin = expected["overlay"][a.split("-")[1]]["sha"] if a.startswith("S-") else expected["baseline"][a[0]]
        assert sha(path.read_bytes()) == pin
    libraries = {arm: load(scratch / "lib" / arm) for arm in ARMS}
    evidence = scratch / f"{split}.jsonl"
    receipts = scratch / f"{split}-attempts.jsonl"
    seen = set()
    done = set()
    for path, target in ((receipts, seen), (evidence, done)):
        if path.exists():
            for line in path.read_text().splitlines():
                key = json.loads(line)["id"]
                assert key not in target
                target.add(key)
    if seen != done:
        raise SystemExit(f"Unresolved begun cells, preserve before resuming: {sorted(seen - done)}")

    generate = development if split == "dev" else fresh
    with evidence.open("a") as rows, receipts.open("a") as attempts:
        for index, (key, family, length, seed, primary) in enumerate(catalog()[split]):
            source = generate(key, length, seed)
            assert len(source) == length, (key, length, len(source))
            condition = {"key": key, "family": family, "n": length, "seed": seed,
                         "primary": primary, "source": sha(source)}
            settings = [(preset, team, MEMORY) for preset, team in SETTINGS]
            if index == 0:
                settings.append((8, 1, MEMORY - 1))
            for preset, team, memory in settings:
                for arm in ARMS:
                    cell = f"{key}/{arm}/{preset}/{team}/{memory}"
                    if cell in done:
                        continue
                    append(attempts, {"id": cell})
                    row = record(libraries, dict(condition, id=cell), source, arm, preset, team, memory)
                    append(rows, row)
            print(key, "recorded", flush=True)


if __name__ == "__main__":
    if not __debug__:
        raise RuntimeError("assertions required")
    cli = argparse.ArgumentParser()
    cli.add_argument("split", choices=("dev", "fresh"))
    cli.add_argument("scratch", type=Path)
    args = cli.parse_args()
    run(args.split, args.scratch.resolve())
