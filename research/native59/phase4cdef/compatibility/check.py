# SPDX-License-Identifier: Apache-2.0
"""Verify only the four trusted rebuild fixtures against an archived main build."""
import bz2
import csv
import ctypes
import hashlib
import importlib.util
import os
from pathlib import Path
import random
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
MAIN = "8e2d15029a09eebb9060f473a774c944774304c8"
INTRO = "48ae28eb751103a78cf617b71b87fdf780082011"
TREE = "fuzz/corpus/srbframe"


def require(cond):
    if not cond:
        raise RuntimeError("fixture verification failed")


def run(*args, cwd=ROOT):
    return subprocess.check_output(args, cwd=cwd)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def originals():
    rng = random.Random(5)
    words = b"alpha beta stream rebuild layout the of and memory frame".split()
    text = b" ".join(rng.choice(words) for _ in range(8000))
    require(sha(text) == "6b13a6fa1634bccb049aab7e7f3ac6354b21ac86d1f788c4ca0200ee8aea3fe7")
    return [bz2.compress(text, 9), bz2.compress(text[:20000], 1) + bz2.compress(text[20000:], 9)]


def build(main, tmp):
    for item in run("git", "ls-tree", "-rz", MAIN, "--", "src", "Makefile", "experimental.mk").split(b"\0"):
        if not item:
            continue
        meta, name = item.split(b"\t")
        data = (main/name.decode()).read_bytes()
        require(hashlib.sha1(b"blob %d\0" % len(data) + data).hexdigest().encode() == meta.split()[2])
    lib = main/"build/libkolmo.a"
    run("cc", "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", "-I", main/"src",
        HERE/"check.c", lib, "-lpthread", "-lm", "-o", tmp/"check")
    print("libkolmo.a", sha(lib.read_bytes()), "kolmo", sha((main/"build/kolmo").read_bytes()), file=sys.stderr)
    for name in ["bindings/rust/src/lib.rs", "bindings/python/kolmo.py"]:
        (tmp/Path(name).name).write_bytes(run("git", "show", MAIN+":"+name))
    run("rustc", "--edition=2021", "--crate-name", "kolmo", "--crate-type", "rlib",
        "lib.rs", "-o", "libkolmo.rlib", cwd=tmp)
    run("rustc", "--edition=2021", HERE/"binding.rs", "--extern", "kolmo=libkolmo.rlib",
        "-L", "native="+str(lib.parent), "-l", "static=kolmo", "-o", "rust", cwd=tmp)
    shared = tmp/"libkolmo.dylib"
    run("cc", "-dynamiclib", "-Xlinker", "-force_load", "-Xlinker", lib, "-o", shared, "-lpthread", "-lm")
    os.environ["KOLMO_LIB"] = str(shared)
    spec = importlib.util.spec_from_file_location("kolmo", tmp/"kolmo.py")
    py = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(py)
    require(py._lib._name == str(shared))
    return py


def check_binding(py, blob, raw, mem, t):
    n = len(raw)
    require(py.decompress(blob, t, mem, n) == raw)
    require(py.read_range(blob, 121, 129, t) == raw[121:250])
    for m, z, rc in [(mem-1, n, -12), (mem, n-1, -7)]:
        try:
            py.decompress(blob, t, m, z)
        except ValueError as exc:
            require(str(exc) == str(py._error(rc)))
        else:
            raise RuntimeError("limit ignored")


def verify(main, tmp):
    lib = ctypes.CDLL(None)
    require(not lib.pthread_set_qos_class_self_np(9, 0) and lib.qos_class_self() == 9)
    py = build(main, tmp)
    with (HERE.parent/"qualification/recovery.tsv").open() as f:
        old = {r["path"]: r for r in csv.DictReader(f, delimiter="\t")}
    writer = csv.writer(sys.stdout, delimiter="\t", lineterminator="\n")
    writer.writerow("case bytes original_sha256 archive_sha256 Ue_sha256 T declared query_lines query_bytes C Python Rust enc9e encUe".split())
    for i, raw in enumerate(originals(), 1):
        name = f"t{i}"
        p = tmp/name
        p.write_bytes(raw)
        blobs = {}
        for label, child in [("9e", 18), ("Ue", 7)]:
            rel = f"{TREE}/{name}.{label}.kolmo"
            blob = (ROOT/rel).read_bytes()
            for rev in [INTRO, MAIN, "HEAD"]:
                require(blob == run("git", "show", rev+":"+rel))
            require(blob[44] == 58 and blob[52:57] == b"CZN1\x0c" and blob[96] == child)
            require(run(main/"build/kolmo", "-"+label, "-T1", "-q", "-c", p) == blob)
            blobs[label] = blob
        rel = f"{TREE}/{name}.9e.kolmo"
        evidence = old[rel]
        require(evidence["main_sha256"] == sha(raw) and evidence["release_bytes"] == "0")
        require(evidence["main_rc"] == "0" and evidence["release_rc"] == "1")
        rows = [list(map(int, line.split())) for line in run(tmp/"check", ROOT/rel, p).splitlines()]
        require([row[0] for row in rows] == [1,4,10] and len({r[1] for r in rows}) == 1)
        run(tmp/"rust", ROOT/rel, p, str(rows[0][1]))
        for t, mem, count, size in rows:
            check_binding(py, blobs["9e"], raw, mem, t)
            writer.writerow([name, len(raw), sha(raw), sha(blobs["9e"]), sha(blobs["Ue"]),
                             t, mem, count, size, *["pass"]*5])


if __name__ == "__main__":
    if sys.platform != "darwin" or len(sys.argv) != 2:
        sys.exit("Apple replay, pass a pinned 8e2d1502 build root")
    with tempfile.TemporaryDirectory() as folder:
        verify(Path(sys.argv[1]).resolve(), Path(folder))
