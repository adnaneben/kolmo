# SPDX-License-Identifier: Apache-2.0
"""Single-process ASan and UBSan checks plus independent transcript reads."""
import hashlib
import importlib.util
import os
from pathlib import Path
import subprocess
import sys
from d2 import generate
from study import LAB, CC, sha


def readback(data, reader):
    index = 0
    count = 0
    digests = [hashlib.sha256() for _ in range(3)]
    while index < len(data):
        triple = []
        for slot in range(3):
            n = int.from_bytes(data[index:index+4], "little")
            assert n > 0
            chunk = data[index+4:index+4+n]
            digests[slot].update(data[index:index+4+n])
            assert n == len(chunk)
            index += 4+n
            triple.append(chunk)
        x, wire, out = triple
        assert x == out and sha(x) == sha(out)
        if reader:
            assert reader(wire,len(x)) == x
            for invalid in [wire[:-1], wire+b"0"]:
                try:
                    reader(invalid,len(x))
                except ValueError:
                    continue
                raise AssertionError("noncanonical length accepted")
        count += 1
    assert count and index == len(data)
    print(count, *(s.hexdigest() for s in digests))


def audit(scratch):
    generate(scratch)
    for name, mode in [("D",0), ("ungated",1), ("delay8",2), ("tiny",3),
                       ("literal",4), ("D2",0)]:
        program = scratch/name
        reader = None
        if mode == 0:
            path = scratch/"d2ref.py" if name=="D2" else LAB/"ref.py"
            spec = importlib.util.spec_from_file_location("reader", path)
            module = importlib.util.module_from_spec(spec)
            spec.loader.exec_module(module)
            reader = module.decode
        source = scratch/"audit.c"
        source.write_text((LAB/"audit.c").read_text().replace(
            '#include "d.c"', '#include <d.c>'))
        headers = scratch if name=="D2" else LAB
        subprocess.run([CC, "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror",
                        "-fsanitize=address,undefined", "-fno-sanitize-recover=all",
                        "-fno-omit-frame-pointer", "-DD_MODE="+str(mode),
                        "-I"+str(headers), source, "-o", program], check=True)
        result = subprocess.run([program], check=True, capture_output=True,
                                env={**os.environ, "ASAN_OPTIONS":"halt_on_error=1"})
        print(name, result.stderr.decode().strip())
        readback(result.stdout, reader)


if __name__ == "__main__":
    scratch = Path(sys.argv[1])
    if not __debug__ or not scratch.is_absolute() or any(scratch.iterdir()):
        raise ValueError("use assertions and empty scratch")
    audit(scratch)
