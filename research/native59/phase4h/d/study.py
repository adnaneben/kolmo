# SPDX-License-Identifier: Apache-2.0
"""Untimed D wave from the repository root. New empty absolute scratch."""
import csv
import ctypes as c
import hashlib
import json
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys

from inputs import generate, SEED
from ref import decode

P = Path("research/native59")
LAB = P / "phase4h/d"
H = P / "phase4g/h"
M = P / "phase4c/model"
CC = os.getenv("CC", "cc")
FLAGS = "-O3 -std=c11 -Wall -Wextra -Werror -ffp-contract=off -fPIC -shared".split()
CELLS = 43
ALL = 1023
PAIRS = ["01", "12", "23", "34", "45", "67", "89"]


def sha(data):
    return hashlib.sha256(data).hexdigest()


def instrument(path, omit):
    text = path.read_text()
    def sub(a, b):
        nonlocal text
        if text.count(a) != 1:
            raise ValueError(a)
        text = text.replace(a, b)

    anchor = "unsigned bit = reading ? code <= cut : (in[i] >> k) & 1u;"
    sub(anchor, anchor + "\n note(0,!bit,bit?p1:65536-p1,65536,i);")
    dot = "dot += (a[j] + b[j]) * feature[j];"
    update = "observe(page[j]->count[node - 1], bit);"
    sel = "if (j==MODELS || (banks & (1u<<j)))" if omit else ""
    sub(dot, sel + "{ if (trace) trace[DOT]++; " + dot + " }")
    sub(update, sel + "{ if (trace) trace[HISTORIES]++; " + update + " }")
    if omit:
        for a in ["uint32_t k = scatter(keys[j] * 33 + byte);",
                  "for (unsigned j = 0; j < MODELS; ++j) {",
                  "int step = feature[j] * error;"]:
            skip = "if (j<MODELS && !(banks & (1u<<j))) continue;"
            sub(a, a + skip if a.endswith("{") else skip + "\n" + a)
    (path.parent/"instrument.c").write_text(text)


def libraries(scratch):
    # D-mode numbers correspond to the enum in d.c. All others are H controls.
    for name in ["H", "compact", "sparse", "omission",
                 "D", "ungated", "delay8", "tiny", "literal"]:
        path = scratch/name
        path.mkdir()
        if name in ["H", "compact", "sparse", "omission"]:
            shutil.copy(M/"model.c", path)
            shutil.copy(H/"compact.h", path)
            changes = {"compact": ["compact"], "sparse": ["compact", "sparse"]}
            for change in changes.get(name, []):
                subprocess.run(["patch", "-s", "-d", path, "-p0"],
                               input=(H/(change+".patch")).read_bytes(), check=True)
            instrument(path/"model.c", name == "omission")
            src, opts = LAB/"h_lab.c", ["-I"+str(path), "-I"+str(M)]
        else:
            mode = ["D", "ungated", "delay8", "tiny", "literal"].index(name)
            src, opts = LAB/"d_lab.c", ["-DD_MODE="+str(mode)]
        out = path/"study.so"
        subprocess.run([CC, *FLAGS, *opts, src, "-lm", "-o", out], check=True)
        binary = c.CDLL(str(out))
        binary.study.restype = c.c_size_t
        yield name, binary
    for name, src in [("plain_H", M/"model.c"), ("plain_D", LAB/"d.c")]:
        out = scratch/(name+".so")
        subprocess.run([CC, *FLAGS, src, "-o", out], check=True)
        yield name, c.CDLL(str(out))


def arms():
    for name in ["H", "compact", "sparse"]:
        yield name, name, ALL, 2
    for remove in list("0123456789") + PAIRS:
        mask = ALL - sum(1 << int(j) for j in remove)
        yield "omit"+remove, "omission", mask, 2
    yield "keep0124", "omission", 23, 2
    yield "backoff", "H", ALL, 1
    for name in ["D", "ungated", "delay8", "tiny", "literal"]:
        yield name, name, 0, 0


def rows(libs):
    for family, x in generate():
        n = len(x)
        assert 4096 <= n <= 32768
        output = c.create_string_buffer(16*n+32)
        restored = c.create_string_buffer(n)
        check = c.create_string_buffer(2*n+4096)
        for name, lib, banks, mode in arms():
            if os.getenv("D_VERBOSE"):
                print(family, name, file=sys.stderr, flush=True)
            stats = (c.c_double*(2*CELLS))()
            extra = [banks, mode] if mode else []
            z = libs[lib].study(x, c.c_size_t(n), output, restored, stats, *extra)
            assert n == len(restored.raw) and restored.raw == x
            stored, size, end = map(int, stats[10:13])
            wire = output.raw[:z]
            if name == "H":
                baseline = wire
            if name in ["compact", "sparse"]:
                assert wire == baseline
            if name in ["H", "compact", "sparse", "backoff"]:
                assert libs["plain_H"].m4_pack_variant(x,n,check,2*n+4096,mode) == z
                assert wire == check.raw[:z]
            if name == "D":
                assert libs["plain_D"].h4d_enc(x,n,check,2*n+4096) == stored
                if stored:
                    assert wire == check.raw[:z] and decode(wire,n) == x
            emitted = stored or (z if mode else 0)
            header = 16 if mode else 4
            ideal = sum(stats[2:6])
            binary = sum(stats[13:43:3])
            calibration = sum(abs(stats[i+1]-stats[i+2]) for i in range(13,43,3))
            def describe(v):
                return f"{v:.6f}"
            censored = bool(mode and not stored)
            empirical = 8*(z-header)
            yield dict(family=family, raw=n, arm=name, mask=banks or "",
                       input_sha=sha(x), trial_wire_sha=sha(wire),
                       restored_sha=sha(restored.raw), wire=emitted or "",
                       status="coded" if stored else ("M4_raw" if mode else "decline"),
                       attempted=z if not censored else "",
                       price=min(n,stored) if stored else n,
                       header=header if emitted else 0, final=end if emitted else 0,
                       payload=emitted-header-end if emitted else 0,
                       model_B=size, stage_B=0 if mode else n-1,
                       actual_enc_steps=int(stats[0] if mode else stats[CELLS]),
                       actual_dec_steps=int(stats[CELLS] if mode else stats[0]) if stored else 0,
                       enc_dot=int(stats[1]), enc_observe=int(stats[9]),
                       trial_steps=int(stats[0]), binary_events=int(binary),
                       h_bit=describe(stats[2]), match_bit=describe(stats[3]),
                       high_bit=describe(stats[4]), low_bit=describe(stats[5]),
                       loss_bit=describe(ideal),
                       first256_bit=describe(stats[6]), last_half_bit=describe(stats[7]),
                       binary_brier=describe(stats[8]/binary) if binary else "",
                       binary_ece10=describe(calibration/binary) if binary else "",
                       termination_and_error_bit="" if censored else describe(empirical-ideal))


def main(scratch):
    if not __debug__ or not scratch.is_absolute() or any(scratch.iterdir()):
        raise ValueError("use assertions and fresh absolute scratch")
    libs = dict(libraries(scratch))
    results = list(rows(libs))
    with (scratch/"wave.csv").open("w", newline="") as stream:
        writer = csv.DictWriter(stream, fieldnames=results[0], lineterminator="\n")
        writer.writeheader()
        writer.writerows(results)
    paths = [LAB/p for p in ["d.c","lab.h","d_lab.c","h_lab.c","study.py","ref.py","inputs.py"]]
    paths += [M/"model.c", M/"model.h", H/"compact.patch", H/"compact.h", H/"sparse.patch"]
    metadata = dict(seed=SEED, root="0d80020ebb3f464f3362a2a93b87edede04765db",
                    host=platform.system()+"/"+platform.machine(), python=platform.python_version(),
                    cc=subprocess.check_output([CC,"--version"],text=True).splitlines()[0],
                    flags=FLAGS, sources={str(p):sha(p.read_bytes()) for p in paths},
                    binaries={k:sha(Path(v._name).read_bytes()) for k,v in libs.items()},
                    rows=len(results), csv=sha((scratch/"wave.csv").read_bytes()))
    (scratch/"wave.json").write_text(json.dumps(metadata, sort_keys=True,indent=2)+"\n")


if __name__ == "__main__":
    main(Path(sys.argv[1]))
