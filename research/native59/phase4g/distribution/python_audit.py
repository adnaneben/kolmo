#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Local Py3.11 sdist pair, reserialization control and Mac wheel from the first sdist."""
import copy
import gzip
import importlib.metadata
import io
import os
from pathlib import Path
import platform
import sys
import tarfile
import tempfile
import zipfile
import zlib

from audit import BASE, PIN, inputs, pinned_sources, require, run, sha
from sdist_check import inspect as prior_inspect


def sdist(root):
    src = run("git", "archive", PIN, "bindings/python")
    with tarfile.open(fileobj=io.BytesIO(src)) as t:
        t.extractall(root, filter="data")  # trusted Git tree
    run(sys.executable, "-B", "setup.py", "-q", "sdist", "--dist-dir", root / "out",
        cwd=root / "bindings/python")
    path, = (root / "out").glob("*.tar.gz")
    require(path.name == "kolmoc-0.0.2.tar.gz", path)
    return path


def raw_header(data):
    # These samples have no extra fields, comments or header CRCs.
    require(data[:3] == b"\x1f\x8b\x08" and data[3] in (0, 8), "unknown gzip header")
    name = data[10:data.index(b"\0", 10)].decode() if data[3] == 8 else "-"
    return data[3], name, data[8], data[9]


def physical(data):
    # Count actual 512-byte headers including those tarfile hides from getmembers().
    offset = count = pax = 0
    while data[offset:offset + 512] != bytes(512):
        block = data[offset:offset + 512]
        require(len(block) == 512, "short tar")
        n = int(block[124:136].strip(b"\0 "), 8)
        count += 1
        pax += block[156:157] == b"x"
        offset += 512 + (n + 511) // 512 * 512
    require(len(data) >= offset + 1024 and not any(data[offset:]), "tar tail")
    return count, pax


def summarize(path, native, label, f):
    raw = path.read_bytes()
    body = gzip.decompress(raw)
    rebuilt = io.BytesIO()
    meta = {}
    files = {}
    with tarfile.open(fileobj=io.BytesIO(body)) as archive, \
            tarfile.open(fileobj=rebuilt, mode="w", format=tarfile.PAX_FORMAT) as dest:
        for m in archive:
            require(m.name not in meta and (m.isdir() or m.isfile()), m.name)
            new = copy.copy(m)
            new.mtime = 0
            new.pax_headers = {k: v for k, v in m.pax_headers.items() if k != "mtime"}
            data = archive.extractfile(m).read() if m.isfile() else None
            if data is not None:
                rel = Path(m.name).relative_to("kolmoc-0.0.2").as_posix()
                files[rel] = data
            dest.addfile(new, io.BytesIO(data) if data is not None else None)
            meta[m.name] = (m.mtime, m.isfile(), m.mode, m.uid, m.gid, m.uname, m.gname, m.type,
                            m.size, m.linkname, m.devmajor, m.devminor, sorted(new.pax_headers.items()))
    require({n: b for n, b in files.items() if n.startswith("native/")} == native, "sdist native")
    require([p for p in files if Path(p).name in ("LICENSE", "NOTICE")] ==
            ["native/src/algo/sais/LICENSE"], "sdist notices")
    require(not any(p.endswith(".o") for p in files), "sdist objects")
    normal = rebuilt.getvalue()
    rewritten = gzip.compress(normal, mtime=0)
    prior = prior_inspect(path)
    require(sha(rewritten) == prior["canonical"], "old canonicalization not reproduced")
    for kind, stream, tar in [("raw", raw, body), ("rewritten", rewritten, normal)]:
        print(label, kind, len(stream), sha(stream), *raw_header(stream), len(tar), sha(tar),
              *physical(tar), len(meta), len(files), prior["normalized"], sep="\t", file=f)
    return files, meta, rewritten


def compare(first, second, native, report):
    with (report / "sdist.tsv").open("w") as f:
        print("sample\tstate\tgzip_bytes\tgzip_sha256\tflags\tfname\txfl\tos\ttar_bytes\ttar_sha256\t"
              "physical_headers\tpax_x_headers\tlogical_members\tfiles\tpayload_sha256", file=f)
        a, x, ra = summarize(first, native, "A", f)
        b, y, rb = summarize(second, native, "B", f)
        # Change only a gzip OS byte, leaving tar, compressed body, name and times untouched.
        test = bytearray(first.read_bytes())
        test[9] = 3 if test[9] != 3 else 255
        control = first.with_name("control.tar.gz")
        control.write_bytes(test)
        c, z, rc = summarize(control, native, "A_os_control", f)
    require(a == b == c and x == z and list(x) == list(y), "payload/order mismatch")
    require(all(x[k][1:] == y[k][1:] for k in x), "other parsed metadata changed")
    require(ra == rb == rc, "rewritten bytes differ")
    changed = [k for k in x if x[k] != y[k]]
    n = sum(x[k][1] for k in changed)
    with (report / "sdist-check.txt").open("w") as f:
        print("python", platform.python_version(), "zlib", zlib.ZLIB_RUNTIME_VERSION, file=f)
        for name in ("setuptools", "wheel"):
            print(name, importlib.metadata.version(name), file=f)
        print("SOURCE_DATE_EPOCH", os.environ["SOURCE_DATE_EPOCH"], file=f)
        print("raw_equal", first.read_bytes() == second.read_bytes(), file=f)
        print("gzip_mtime_equal", first.read_bytes()[4:8] == second.read_bytes()[4:8], file=f)
        print("changed_member_mtimes", len(changed), "files", n, "directories", len(changed)-n, file=f)
        print(*changed, sep="\n", file=f)


def wheel(sdist_path, root, report):
    with tarfile.open(sdist_path) as t:
        t.extractall(root, filter="data")
    env = dict(os.environ, ARCHFLAGS="-arch arm64", MACOSX_DEPLOYMENT_TARGET="11.0",
               _PYTHON_HOST_PLATFORM="macosx-11.0-arm64")
    run(sys.executable, "-B", "setup.py", "-q", "bdist_wheel", "--dist-dir", root / "out",
        cwd=root / "kolmoc-0.0.2", env=env)
    path, = (root / "out").glob("*.whl")
    site = root / "unpacked"
    with zipfile.ZipFile(path) as z, (report / "wheel-members.tsv").open("w") as f:
        require(len(z.namelist()) == len(set(z.namelist())), "duplicate wheel paths")
        print("path\tbytes\tsha256", file=f)
        for name in sorted(z.namelist()):
            data = z.read(name)
            print(name, len(data), sha(data), sep="\t", file=f)
        z.extractall(site)
    library = site / "libkolmo.dylib"
    require(run("lipo", "-archs", library).strip() == b"arm64", "architecture")
    require(b"_kolmo_sais_bwt_aux" in run("nm", "-gU", library).split(), "bundled sorter")
    deps = run("otool", "-L", library).decode().splitlines()[1:]
    require(all(line.strip().startswith(("@loader_path/libkolmo.dylib ", "/usr/lib/"))
                for line in deps), "dylib dependency")
    (report / "wheel-link.txt").write_text("\n".join(deps) + "\n")
    inputs(root / "fuzz/corpus/srbframe")
    out = run(sys.executable, "-I", "-B", BASE / "wheel_check.py", path, site, root, cwd=root)
    require(len(out.splitlines()) == 7, "wheel matrix")
    (report / "wheel.tsv").write_bytes(out)


def main(report):
    require(sys.platform == "darwin" and platform.machine() == "arm64", "Apple arm64 only")
    report.mkdir(parents=True, exist_ok=True)
    for key in ("KOLMO_LIB", "KOLMO_NO_ASM", "CC", "CFLAGS", "ARCHFLAGS", "PYTHONPATH"):
        os.environ.pop(key, None)
    os.environ.update(PIP_NO_INDEX="1", PYTHONHASHSEED="0",
                      SOURCE_DATE_EPOCH=run("git", "show", "-s", "--format=%ct", PIN).decode().strip())
    _, native = pinned_sources("python")
    with tempfile.TemporaryDirectory() as temp:
        root = Path(temp)
        a = sdist(root / "A")
        b = sdist(root / "B")
        compare(a, b, native, report)
        wheel(a, root / "wheel", report)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
