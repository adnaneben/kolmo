"""Independent post-encode validation. Never pass prior rows to the driver."""
import csv
import hashlib
from pathlib import Path
import subprocess
import sys

if not __debug__:
    raise RuntimeError("assertions required")
root, out = map(Path, sys.argv[1:])
source = root / "build/p4x"
def digest(data):
    return hashlib.sha256(data).hexdigest()

def emit(i, path, audit=False):
    data = path.read_bytes()
    cmd = [out / "run", path]
    if audit:
        cmd.append("audit")
    info, payload = subprocess.check_output(cmd).split(b"\n", 1)
    n, z, heap, decode, arm = map(int, info.split())
    frame, raw = payload[:z], payload[z:]
    assert n == len(data) and raw == data and path.read_bytes() == data
    assert digest(raw) == digest(data) and frame[:4] == b"P4X1"
    with (out / f"{i}.p4x").open("xb") as f:
        f.write(frame)
    print(i, n, z, heap, decode, arm, flush=True)
    return dict(index=i, n=n, raw_sha256=digest(data), frame=z, stored=arm,
                encode_heap=heap, decode_heap=decode, frame_sha256=digest(frame),
                restore_sha256=digest(raw))

def save(name, rows):
    with (out / name).open("x") as f:
        w = csv.DictWriter(f, fieldnames=rows[0], lineterminator="\n")
        w.writeheader()
        w.writerows(rows)

small = []
for i, data in enumerate([b"", b"x", bytes(range(128)), b"a" * 2048,
                          b"the token lambda = value + 1\n" * 96,
                          (source / "inputs/8.bin").read_bytes()[:4096]]):
    name = f"tiny{i}"
    p = out / (name + ".bin")
    p.write_bytes(data)
    small.append(emit(name, p, True))
save("small.csv", small)
rows = [emit(i, source / f"inputs/{i}.bin") for i in range(18)]
# Comparator access only after all 18 fresh encodes and restores.
with (source / "frames.csv").open() as f:
    prior = list(csv.DictReader(f))
with (source / "panel.csv").open() as f:
    panel = list(csv.DictReader(f))
for row, item in zip(rows, panel[:18]):
    assert row["raw_sha256"] == item["sha256"]
    pair = {r["config"]:r for r in prior if r["panel"] == item["panel"]
            and r["name"] == item["name"] and r["config"] in ("A", "B")}
    a, b = pair["A"], pair["B"]
    choice = "A" if int(a["frame"]) <= int(b["frame"]) else "B"
    ref = pair[choice]
    assert row["frame"] == int(ref["frame"]) and row["stored"] == int(ref["stored"])
    assert row["frame_sha256"] == ref["sha256"] and ref["verified"] == "1"
    row.update(panel=item["panel"], name=item["name"], A=a["frame"], B=b["frame"],
               winner=choice, verified=1)
assert len(panel) >= len(rows)
save("panel.csv", rows)
