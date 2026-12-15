# SPDX-License-Identifier: Apache-2.0
"""Inspect one locally built wheel and exercise the two exposed rebuilds."""
import bz2
import hashlib
import importlib.metadata
from pathlib import Path
import random
import sys
import zipfile


def require(value):
    if not value:
        raise RuntimeError("wheel verification failed")


def expect_error(call, expected):
    try:
        call()
    except ValueError as exc:
        require(str(exc) == expected)
    else:
        raise RuntimeError("wheel limit ignored")


def main():
    require(len(sys.argv) == 4)
    wheel, target, root = map(Path, sys.argv[1:])
    wheel, target, root = wheel.resolve(), target.resolve(), root.resolve()
    with zipfile.ZipFile(wheel) as archive:
        names = archive.namelist()
        objects = [name for name in names if name.endswith(".o")]
        object_bytes = sum(archive.getinfo(name).file_size for name in objects)
        license_file = any(Path(name).name == "LICENSE" for name in names)
        notice_file = any(Path(name).name == "NOTICE" for name in names)
    require("kolmo.py" in names)
    require(any(Path(name).name in ("libkolmo.so", "libkolmo.dylib") for name in names))
    digest = hashlib.sha256(wheel.read_bytes()).hexdigest()
    distributions = [d for d in importlib.metadata.distributions(path=[str(target)])
                     if d.metadata["Name"].lower() == "kolmoc"]
    require(len(distributions) == 1)
    version = distributions[0].version
    sys.path.insert(0, str(target))
    import kolmo
    require(target in Path(kolmo.__file__).resolve().parents)
    require(target in Path(kolmo._lib._name).resolve().parents)

    rng = random.Random(5)
    words = b"alpha beta stream rebuild layout the of and memory frame".split()
    text = b" ".join(rng.choice(words) for _ in range(8000))
    originals = [bz2.compress(text, 9),
                 bz2.compress(text[:20000], 1) + bz2.compress(text[20000:], 9)]
    print("wheel\tversion\twheel_bytes\twheel_sha256\tmembers\tobjects\tobject_bytes\tLICENSE\tNOTICE\tcase\tT\tfull\trange\tshort_memory\tshort_output")
    for index, raw in enumerate(originals, 1):
        blob = (root / f"fuzz/corpus/srbframe/t{index}.9e.kolmo").read_bytes()
        require(blob[44] == 58 and blob[52:57] == b"CZN1\x0c" and blob[96] == 18)
        for threads in (1, 4, 10):
            require(kolmo.decompress(blob, threads, 39903200, len(raw)) == raw)
            require(kolmo.read_range(blob, 121, 129, threads) == raw[121:250])
            expect_error(lambda: kolmo.decompress(blob, threads, 39903199, len(raw)),
                         str(kolmo._error(-12)))
            expect_error(lambda: kolmo.decompress(blob, threads, 39903200, len(raw) - 1),
                         str(kolmo._error(-7)))
            print("\t".join(map(str, [wheel.name, version, wheel.stat().st_size, digest,
                  len(names), len(objects), object_bytes, int(license_file), int(notice_file),
                  f"t{index}", threads, "pass", "pass", "pass", "pass"])))


if __name__ == "__main__":
    main()
