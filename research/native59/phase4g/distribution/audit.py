#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Offline Apple arm64 crate replay on trusted local pinned sources. Python >= 3.11."""
import csv
import hashlib
import io
import os
from pathlib import Path
import platform
import shutil
import subprocess
import sys
import tarfile
import tempfile
import tomllib

HERE = Path(__file__).resolve().parent
BASE = HERE.parents[1] / "phase4cdef/compatibility"
sys.path.insert(0, str(BASE))
from check import originals

PIN = "8e2d15029a09eebb9060f473a774c944774304c8"
CRATE = "kolmo-0.0.2"
LOCK = (HERE / "build-deps.lock").read_bytes()


def require(cond, what):
    if not cond:
        raise ValueError(what)


def run(*args, cwd=HERE.parents[3], env=None):
    return subprocess.check_output(args, cwd=cwd, env=env)


def sha(data):
    return hashlib.sha256(data).hexdigest()


def snapshot(*paths):
    raw = run("git", "archive", PIN, *paths)
    with tarfile.open(fileobj=io.BytesIO(raw)) as t:
        return {m.name: t.extractfile(m).read() for m in t if m.isfile()}


def write_files(dest, files):
    for name, data in files.items():
        path = dest / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)


def inputs(folder):
    # Reconstruction from the earlier sibling analysis, checked against recorded hashes.
    with (BASE / "recovery.tsv").open() as f:
        known = {row["case"]: row for row in csv.DictReader(f, delimiter="\t")}
    cases = {}
    for n, raw in enumerate(originals(), 1):
        case = f"t{n}"
        fn = case + ".9e.kolmo"
        blob = run("git", "show", PIN + ":fuzz/corpus/srbframe/" + fn)
        require(blob[:5] == blob[52:57] == b"CZN1\x0c" and blob[44] == 58 and blob[96] == 18
                and blob[11] == 42 and len(blob) == 48 + int.from_bytes(blob[36:40], "little"),
                "fixture structure")
        require((sha(raw), sha(blob)) == (known[case]["original_sha256"], known[case]["archive_sha256"]),
                "fixture digest")
        write_files(folder, {fn: blob, case + ".bz2": raw})
        cases[case] = (raw, blob)
    return cases


def pinned_sources(language):
    prefix = f"bindings/{language}/"
    tree = snapshot("src", prefix, "LICENSE", "NOTICE")
    native = {"native/" + p: data for p, data in tree.items() if p.startswith("src/")
              and (not p.startswith("src/experimental/") or Path(p).name.startswith("frontier_"))}
    mirror = {p.removeprefix(prefix): b for p, b in tree.items() if p.startswith(prefix)}
    require(len(native) == 192 and native == {p: b for p, b in mirror.items() if p.startswith("native/")},
            language + " mirror vs core")
    return mirror, native


def offline_cache(dest):
    # Copy only the locked crate archives and their sparse index entries to a private Cargo home.
    registry = Path(os.environ.get("CARGO_HOME", Path.home() / ".cargo")) / "registry"
    index, = (registry / "index").glob("index.crates.io-*")
    out = dest / "registry/index" / index.name
    out.mkdir(parents=True)
    shutil.copyfile(index / "config.json", out / "config.json")
    for p in tomllib.loads(LOCK.decode())["package"]:
        name = p["name"]
        if name == "kolmo":
            continue
        entry, = (index / ".cache").rglob(name)
        dst = out / entry.relative_to(index)
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(entry, dst)
        key = Path("cache") / index.name / f"{name}-{p['version']}.crate"
        data = (registry / key).read_bytes()
        require(sha(data) == p["checksum"], key)
        write_files(dest / "registry", {key: data})
    os.environ.update(CARGO_HOME=str(dest), CARGO_NET_OFFLINE="true", CARGO_BUILD_JOBS="1",
                      CARGO_INCREMENTAL="0")


def package(folder, mirror, verify):
    write_files(folder, {**mirror, "Cargo.lock": LOCK})
    for script in ("sync-native.sh", "links-check.sh"):
        (folder / script).chmod(0o755)
    options = [] if verify else ["--no-verify"]
    run("cargo", "package", "--quiet", "--offline", "--locked", *options, cwd=folder)
    return (folder / "target/package" / (CRATE + ".crate")).read_bytes()


def inspect(blob, mirror, native, report):
    members = {}
    with tarfile.open(fileobj=io.BytesIO(blob), mode="r:gz") as t:
        for m in t:
            path = m.name.removeprefix(CRATE + "/")
            require(m.isfile() and path != m.name and path not in members, m.name)
            members[path] = t.extractfile(m).read()
    expected = dict(mirror)
    del expected["links-check.sh"]
    expected["Cargo.toml.orig"] = expected.pop("Cargo.toml")
    expected["Cargo.lock"] = LOCK
    require(set(members) == set(expected) | {"Cargo.toml"}, "crate member set")
    for name, data in expected.items():
        require(data == members[name], name)
    manifest = tomllib.loads(members["Cargo.toml"].decode())
    pkg = manifest["package"]
    require((pkg["name"], pkg["version"], pkg["license"], pkg["links"]) ==
            ("kolmo", "0.0.2", "Apache-2.0", "kolmo"), "normalized Cargo metadata")
    require(manifest["build-dependencies"] == {"cc": {"version": "1.2", "features": ["parallel"]}},
            "cc build dependency")
    notices = [name for name in members if Path(name).name in ("LICENSE", "NOTICE")]
    require(notices == ["native/src/algo/sais/LICENSE"], "licences and notices")
    with (report / "crate-members.tsv").open("w") as f:
        print("path\tbytes\tsha256\talso_equal_pinned_core", file=f)
        for name, data in sorted(members.items()):
            print(name, len(data), sha(data), int(name in native), sep="\t", file=f)
    return members


def consumer(folder, members, report):
    project = folder / "consumer"
    write_files(project, {
        "Cargo.toml": b'[package]\nname="reader"\nversion="0.1.0"\nedition="2021"\n'
                      b'[dependencies]\nkolmo={path="../kolmo-0.0.2",version="=0.0.2"}\n',
        "src/main.rs": (HERE / "consumer.rs").read_bytes(),
    })
    write_files(folder / CRATE, members)
    require(not (folder.parent / "src").exists(), "build.rs fallback")
    cases = inputs(project)
    with (report / "cases.tsv").open("w") as f:
        print("case\toriginal_bytes\toriginal_sha256\trange_121_250_sha256\tframe_bytes\tframe_sha256", file=f)
        for name, (raw, blob) in cases.items():
            print(name, len(raw), sha(raw), sha(raw[121:250]), len(blob), sha(blob), sep="\t", file=f)
    run("cargo", "generate-lockfile", "--offline", "--quiet", cwd=project)
    lock = (project / "Cargo.lock").read_bytes()
    deps = [p for p in tomllib.loads(lock.decode())["package"] if p["name"] != "reader"]
    require(deps == tomllib.loads(LOCK.decode())["package"], "dependency resolution")
    run("cargo", "build", "--quiet", "--offline", "--locked", "--release", cwd=project)
    target = project / "target/release"
    binary = target / "reader"
    lib, = (target / "build").glob("kolmo-*/out/libkolmo_native.a")
    linked = run("otool", "-L", binary).decode().splitlines()[1:]
    require(linked and all("libkolmo" not in item for item in linked), "dynamic linkage")
    symbols = run("nm", "-gU", binary)
    for sym in (b"_kolmo_compress", b"_kolmo_decompress_limited", b"_kolmo_sais_bwt_aux"):
        require(sym in symbols.split(), sym)
    with (report / "rust.tsv").open("wb") as f:
        f.write(b"case\tT\tdecoder_cap\toutput_cap\tfull_bytes\trange_bytes\tmemory_minus_1_rc\t"
                b"output_minus_1_rc\twriter_cap\twriter_minus_1_rc\tarchive_equal\tsame_cap_equal\n")
        for name in cases:
            f.write(run(binary, name, cwd=project))
    with (report / "rust-build.txt").open("w") as f:
        print("consumer.rs", sha((project / "src/main.rs").read_bytes()), file=f)
        print("consumer.lock", sha(lock), file=f)
        for p in [binary, lib]:
            print(p.name, p.stat().st_size, sha(p.read_bytes()), file=f)
        print(*linked, sep="\n", file=f)
        print(run("ar", "-t", lib).decode().strip(), file=f)


def main(report):
    report.mkdir(parents=True, exist_ok=True)
    require(sys.platform == "darwin" and platform.machine() == "arm64", "Apple arm64 only")
    for key in ("CARGO_TARGET_DIR", "RUSTFLAGS", "RUSTC_WRAPPER", "KOLMO_NATIVE", "KOLMO_NO_ASM",
                "CFLAGS", "CC", "AR", "RUSTC", "CARGO_ENCODED_RUSTFLAGS"):
        os.environ.pop(key, None)
    mirror, native = pinned_sources("rust")
    with tempfile.TemporaryDirectory() as tmp:
        root = Path(tmp)
        offline_cache(root / "cache")
        blob = package(root / "one", mirror, True)
        repeat = package(root / "two", mirror, False)
        require(blob == repeat, "repeat crate changed")
        members = inspect(blob, mirror, native, report)
        with (report / "crate.txt").open("w") as f:
            print("pin", PIN, file=f)
            print("tree", run("git", "rev-parse", PIN + ":bindings/rust").decode().strip(), file=f)
            print("cargo package twice", len(blob), sha(blob), file=f)
            print("members", len(members), "native", len(native), file=f)
            print("python", platform.python_version(), file=f)
            for args in [("cargo", "-Vv"), ("rustc", "-Vv"), ("cc", "--version")]:
                print(run(*args).decode().strip(), file=f)
        consumer(root / "clean", members, report)


if __name__ == "__main__":
    main(Path(sys.argv[1]).resolve())
