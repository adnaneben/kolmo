#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Test both actual Kolmo readers on fixtures carrying the old sorter."""
import csv
from pathlib import Path
import shutil
import sys
import tempfile

from anchors import HERE, idle, run, sha
from audit import PIN, check, read, tree
from fixtures import scan


def recover(main):
    idle()
    _, blobs = tree(PIN)
    names = sorted(k for k in blobs if k.startswith(("tests/", "fuzz/corpus/")) and k.endswith(".kolmo"))
    frames = read(blobs, names)
    todo = [k for k in names if any(c in (5, 18) for _, c in scan(frames[k]))]
    manifest = "tests/v12/MANIFEST"
    pairs = (line.split() for line in read(blobs, [manifest])[manifest].decode().splitlines() if line.strip())
    originals = {"tests/v12/" + f: "tests/v12/" + source for f, source in pairs}
    expected = read(blobs, [originals[k] for k in todo if k in originals])
    readers = {"main": main, "release": Path(shutil.which("kolmo"))}
    with (HERE / "anchors/tools.tsv").open() as f:
        hashes = {row["tool"]: row["binary_sha256"] for row in csv.DictReader(f, delimiter="\t")}
    for tool, path in readers.items():
        check(sha(path.read_bytes()) == hashes[tool], "reader fingerprint changed")
    print("path", "original", "main_rc", "main_bytes", "main_sha256", "release_rc",
          "release_bytes", "release_sha256", "release_error", sep="\t")
    with tempfile.TemporaryDirectory() as folder:
        d = Path(folder)
        for name in todo:
            (d / "frame.kolmo").write_bytes(frames[name])
            result = [run(d, [path, "-T1", "-d", "-c", "frame.kolmo"], observe=True)
                      for path in readers.values()]
            (rc, data, _), (old, previous, error) = result
            check(rc == 0 and data, "pinned main failed " + name)
            if name in originals:
                check(data == expected[originals[name]], "pinned bytes differ " + name)
            if old:
                check(old > 0 and not previous, "release wrote output or terminated abnormally")
            else:
                check(data == previous, "readers disagree " + name)
            print(name, originals.get(name, "-"), rc, len(data), sha(data), old, len(previous),
                  sha(previous) if previous else "-", " ".join(error.decode().split()) if old else "-", sep="\t")


if __name__ == "__main__":
    recover(Path(sys.argv[1]).resolve())
