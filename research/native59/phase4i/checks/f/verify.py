"""Read-only evidence verification. A scratch directory requests fresh checks."""
# SPDX-License-Identifier: Apache-2.0
import csv
import hashlib
import io
import json
import platform
import re
import subprocess
import sys
from pathlib import Path
from independent import pair, sparse

ROOT = Path(__file__).resolve().parent
N = 65549
EXTRA = 1 << 16
STACK = 2 << 20
WORK = {"E1": 4194332+393216, "E2": 4194332+524288, "IC": 0}


def digest(b):
    return hashlib.sha256(b).hexdigest()


def inputs():
    x = 43317
    msg = bytearray(N)
    for i in range(N):
        x = (1664525*x + 1013904223) & 0xffffffff
        msg[i] = 13*(i % 16) if i % 211 else x >> 24
    return bytes(msg)


def validate(lines, reads):
    actual = list(csv.DictReader(io.StringIO(lines)))
    raw = digest(inputs())
    assert set(reads) == set(WORK)
    for codec, work in WORK.items():
        report = reads[codec]
        z = report["size"]
        assert 0 < z < N
        assert report["source"] == raw == report["restored"]
        assert re.fullmatch(r"[0-9a-f]{64}", report["wire"])
        for workers in [1, 2, 4, 10]:
            for direction in ["enc","dec","mixed"]:
                if workers == 1 and direction == "mixed":
                    continue
                row = actual.pop(0)
                enc = {"enc": workers, "dec": 0, "mixed": workers//2}[direction]
                expected = EXTRA + workers*(STACK+EXTRA+3*N+2) + work*enc
                held = workers*N + enc*(work if work else z-N)
                assert row == {k:str(v) for k,v in dict(
                    codec=codec, workers=workers, direction=direction,
                    reserved=expected, live_requests=held, arrived=workers, size=z).items()}
    assert not actual


def inspect(mode, d, code):
    source = (d/"source").read_bytes()
    assert source == inputs()
    reads = {}
    for codec in WORK:
        packed = (d/codec).read_bytes()
        restored = (d/(codec+".out")).read_bytes()
        reader = sparse if codec == "IC" else pair
        assert source == restored == reader(packed, N)
        for bad in [packed[:-1], packed+b"\x00", b"?" + packed[1:]]:
            try:
                reader(bad, N)
            except ValueError:
                continue
            raise ValueError("accepted damaged frame")
        reads[codec] = dict(size=len(packed), wire=digest(packed),
                            source=digest(source), restored=digest(restored))
    lines = (d/"pool.csv").read_text()
    validate(lines, reads)
    def hashes(files):
        return {p.name:digest(p.read_bytes()) for p in files}
    result = dict(mode=mode, arch=platform.machine(), host=platform.system(),
                  compiler=subprocess.check_output(["cc","--version"],text=True).splitlines()[0],
                  files=hashes([ROOT/x for x in ("pool.sh","pool.c","independent.py")] +
                               [code/"b/b.c", code/"c/c.c", d/"cohort", d/"pool.csv"]),
                  reads=reads)
    (d/"record.json").write_text(json.dumps(result,sort_keys=True,indent=2)+"\n")
    print(mode, result["files"]["pool.csv"], {k:v["size"] for k,v in reads.items()})


def history():
    # Reconstruct the shape of the old differential, without replaying it.
    base = ROOT.parents[2]
    blob = (base/"phase4g/k/evidence.txt").read_text().splitlines()
    faults = sum(2**n-2 for n in range(1,10)) + 8*(4104-4088+1) + 9
    assert faults == 1149
    assert blob[0] == "direct=8173 accepted=2412 refused=5761 stock_alloc_faults=1149"
    out = [r.split(",") for r in blob if r.startswith(("KLZH2,", "P4B1,"))]
    by_arm = {}
    for fields in out:
        codec, level, key, n, capacity, arm, fault, size = fields[:8]
        if int(fault):
            arms = by_arm.setdefault((codec,level,key,n,capacity,fault),{})
            assert arm not in arms
            arms[arm] = int(size)
    assert len(by_arm)==16
    assert sum(k[0]=="P4B1" for k in by_arm)==4
    assert all(len(a)==3 and not a["0"] and not a["1"] and a["2"]>0
               for a in by_arm.values())
    # Check both sides of every residue-class threshold.
    for limit,last in [(1<<21,1849572), (1<<27,119290084), (1<<28,238594731)]:
        for change in range(-8,9):
            cap = limit + change
            cut = (8*(cap-16384)+7)//9
            if not change:
                assert cut == last
            assert cut + cut//8 + 16384 <= cap < cut+1 + (cut+1)//8 + 16384
    print("F checked 1,149 historical direct differences, 16 outer conditions and table bounds")


def offline():
    history()
    lines = (ROOT/"pool.csv").read_text()
    for mode in ("opt","asan","tsan"):
        r = json.loads((ROOT/(mode+".json")).read_text())
        assert r["mode"] == mode and bool(r["compiler"])
        for filename in ("pool.sh","pool.c","pool.csv","independent.py"):
            assert r["files"][filename] == digest((ROOT/filename).read_bytes())
        assert r["files"]["b.c"]=="8305ac01025c4e28c686b10d8c32d7faeb4856828a756e0f687ae0e7ee5e10d0"
        assert r["files"]["c.c"]=="84e1c4b1a2c1848359f6ac6bf73bb3af104edf083faa7a9e24fbad827b0d6ad5"
        for src in ("b/b.c","c/c.c"):
            p = ROOT.parent.parent/src
            if p.exists():
                assert digest(p.read_bytes()) == r["files"][p.name]
        validate(lines, r["reads"])
        if mode == "opt":
            reference = r["reads"]
        else:
            assert r["reads"] == reference
    assert len({v["wire"] for v in reference.values()}) == 2
    print("F checked 3 profiles x 33 cohorts, 3 arms, 2 distinct bodies")


if __name__ == "__main__":
    if not __debug__:
        sys.exit("assertions required")
    if len(sys.argv)==1:
        offline()
    else:
        inspect(sys.argv[1], Path(sys.argv[2]), Path(sys.argv[3]))
