# SPDX-License-Identifier: Apache-2.0
import csv
from hashlib import sha256
from pathlib import Path
import struct
import subprocess

if not __debug__:
    raise SystemExit("Assertions required")

with open("schedules.csv") as file:
    rows = list(csv.DictReader(file))

print("fixture,raw,transformed,full_frame,raw_sha256,stream_sha256,frame_sha256,restored_sha256")
cross_reads = 0
for case in ("table-model", "table-copy", "blocks"):
    raw, stream, frame, restored = (
        Path(f"{case}.{kind}").read_bytes()
        for kind in ("raw", "stream", "p4x1", "restored")
    )
    assert raw == restored
    assert frame[:4] == b"P4X1"
    assert struct.unpack_from("<II", frame, 8) == (len(stream), len(frame) - 20)
    cases = {row["case"]: row for row in rows if row["fixture"] == case and row["case"] != "race"}
    read = cases["decode"]
    extra = int(read["live_need"]) - int(read["heap_bound"])
    for kind in (("staged",) if case == "blocks" else ("staged", "direct", "exact_frame")):
        pack = cases[kind]
        packed = Path(f"{case}.{kind}").read_bytes()
        assert frame == packed
        cap = max(int(pack["rounded"]), int(read["rounded"]))
        args = (len(raw), len(stream), len(frame), cap, extra, 0 if case == "blocks" else 4)
        stock = subprocess.run(["./stock", *map(str, args)], input=packed,
                               stdout=subprocess.PIPE, check=True)
        assert stock.stdout == raw
        cross_reads += 1
    print(case, len(raw), len(stream), len(frame),
          *(sha256(x).hexdigest() for x in (raw, stream, frame, restored)), sep=",")
assert cross_reads == 7
