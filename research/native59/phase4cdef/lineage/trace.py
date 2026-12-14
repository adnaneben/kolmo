#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Read-only Mac build provenance checks. No codec entry point is executed."""
import argparse
from collections import defaultdict
import ctypes
from hashlib import sha256
from pathlib import Path
import re
import shlex
import subprocess
import sys

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[3]
sys.path.insert(0, str(HERE.parent / "qualification"))
from audit import REVIEW, check, tree, read

X4 = "189f637392c3a23ee45e6ba3f54c48ef11b15787"
GUARDED = "9f2bca02723b50b04d2e8750d64ba5d20156d8a4"
PEER = "569061161275d4bf40fb8d5a78e2804c9eec4867"
MAIN = "8e2d15029a09eebb9060f473a774c944774304c8"
N4 = "research/native59/phase4"
OLD = {"src/" + p for p in REVIEW}
FLAGS = ["-std=c11", "-O3", "-ffp-contract=off"]


def digest(path):
    return sha256(path.read_bytes()).hexdigest()


def run(*args, cwd=ROOT):
    return subprocess.check_output(args, cwd=cwd, text=True)


def check_manifest(package, expected, prefix, rev):
    sums = package / "SHA256SUMS"
    check(digest(sums) == expected, "package digest")
    for line in sums.read_text().splitlines():
        h, name = line.split()
        check(digest(package / name) == h, name)
        if name.endswith(".commit"):
            check((package / name).read_text().strip() == rev, name)
    rows = {}
    for line in (package / "source.sha256").read_text().splitlines():
        h, name = line.split()
        key = (ROOT / prefix / name).resolve().relative_to(ROOT).as_posix()
        check(rows.setdefault(key, h) == h, key)
    _, blobs = tree(rev)
    for key, content in read(blobs, list(rows)).items():
        check(sha256(content).hexdigest() == rows[key], key)
    print("manifest", rev[:8], len(rows), "distinct source hashes,", len(OLD & rows.keys()), "review paths")
    return rows


def includes(base, flags, sources):
    # Compiler dependency generation only. Suppress the Mac SDK metadata entry.
    deps = run("cc", "-MM", *FLAGS, *flags, *sources, cwd=base)
    names = set()
    for line in deps.replace("\\\n", " ").splitlines():
        for name in shlex.split(line.split(":", 1)[1]):
            if Path(name).is_absolute() and name.endswith(".sdk/SDKSettings.json"):
                continue
            names.add((base / name).resolve())
    return names


def closure(label, checkout, rev, paths, allowed=None):
    keys = sorted(p.relative_to(checkout).as_posix() for p in paths)
    _, blobs = tree(rev)
    payload = read(blobs, keys)
    for k in keys:
        check((checkout / k).read_bytes() == payload[k], "changed source " + k)
    if allowed is not None:
        check(set(keys) <= allowed.keys(), "missing dependencies in source manifest")
    hits = sorted(OLD.intersection(keys))
    print("closure", label, len(keys), "project files, review paths", len(hits))
    if hits:
        print("  review", *hits)
    else:
        print("  core", *[k for k in keys if k.startswith("src/")])
    return keys


def symbols(label, binary, required, historical=False):
    names = {n.removeprefix("_") for n in run("nm", "-gUj", binary).splitlines()}
    legacy = sorted(n for n in names if n.startswith(("kolmo_sais_", "kolmo_lzp_", "kolmo_qlfc_",
                                                       "kolmo_bwt_", "kolmo_bsc_", "kbz2_")))
    check(bool(legacy) == historical, "unexpected legacy symbol result " + label)
    check(set(required) <= names, "missing expected symbols in " + label)
    libraries = [Path(x.split()[0]).name for x in run("otool", "-L", binary).splitlines()[1:]]
    print("binary", label, digest(binary), "dynamic", *libraries)
    print("  evidence", *sorted(required), "legacy symbol count", len(legacy))


def p4x(package):
    sources = check_manifest(package, "a8d9e5312ca103c9c713732694e6694ed53fdcb6934cdec49db4d43b11263748", "", X4)
    # Read object membership from the verified build trace, never execute the trace.
    objects, links = {}, {}
    for line in (package / "build.txt").read_text().splitlines():
        if not line.startswith("+ cc "):
            continue
        args = shlex.split(line)
        dest = Path(args[args.index("-o")+1]).name
        if "-c" in args:
            objects[dest] = args[args.index("-c")+1]
        elif dest in ("p4x-A", "p4x-G", "p4x-H"):
            obj = [Path(a).name for a in args if a.endswith(".o")]
            check(sum(a.endswith("/driver.c") for a in args) == 1, dest)
            check("-DTRACK=" + str("AGH".index(dest[-1])) in args, dest)
            links[dest[-1]] = obj
    check(set(links) == set("AGH") and links["G"] == links["H"], "arm object sets")
    check(links["A"][:-1] == links["H"][:-1] and links["A"][-1] == "ref.o" and
          links["H"][-1] == "full.o", "reference and full object sets")
    common = [objects[o] for o in links["A"][:-1]]
    check(len(set(common)) == len(common) == 11 and set(common) <= sources.keys(), "common units")
    flags = ["-Iresearch/native59/phase4b", "-Isrc", "-Itests/independence"]
    print("common objects", *common)
    common_paths = includes(ROOT, flags, common)
    for arm in "AGH":
        frame = objects[links[arm][-1]]
        opts = [] if arm == "A" else ["-DP4E", "-include", "research/native59/phase4e/kernels.h",
                                         "-Db4_inverse=c4_inverse"]
        paths = common_paths | includes(ROOT, flags + opts, [frame])
        cfg = ["-Iresearch/native59/phase4cdef", "-Iresearch/native59/phase4f",
               "-Itests/independence", "-DTRACK=" + str("AGH".index(arm))]
        paths |= includes(ROOT, cfg, ["research/native59/phase4cdef/measurement/driver.c"])
        keys = closure("P4X1-"+arm, ROOT, X4, paths, sources)
        check(not OLD.intersection(keys), "legacy dependency in P4X1")
        print("  frame", frame)
        symbols(arm, package / ("p4x-"+arm), ["m4_pack", "b4_pack", "x4_pack", "f4_safe_plan",
                                             "c4_inverse", "e4_delta", "kolmo_krans_compress_lim"])
    check(digest(package / "p4x-A") == digest(package / "p4x-A2"), "A/A2")
    model = "research/native59/phase4c/model/model.c"
    deps = includes(ROOT, flags, [model])
    check(deps == {ROOT / model, ROOT / model.replace(".c", ".h")}, "M4 project dependencies")
    print("M4C1 isolated project inputs", model, "and model.h")


def n4(guarded, peer):
    old = check_manifest(guarded, "68128e4c873ab08a30b48c9d6b01fcd7f8d0db971a91037742c06c602d6f6e57",
                         N4, GUARDED)
    check(not OLD.intersection(old), "legacy dependency in guarded source inventory")
    symbols("guarded-N4", guarded / "p4-native", ["p3_model_encode", "klzp_encode_work",
                                                  "krans_encode", "p4_pack_crew"])
    check(run("git", "rev-parse", "HEAD", cwd=peer).strip() == PEER, "wrong N4 peer revision")
    d = peer / N4
    units = """../../../src/algo/par.c ../phase3/chains/chains.c ../phase3/filters.c pipeline.c
        ../phase3/model/model.c sort/sort.c inverse/inverse.c model/copies.c model/lagans.c
        ../rank.c ../compact.c ../../../src/algo/klzp/klzp.c ../../../src/algo/krange/krange.c exercise.c""".split()
    for mode, extra in [("native", []), ("scalar", ["-DKLZP_NO_SIMD", "-DP4_SCALAR"])]:
        flags = ["-I.", "-I../phase3", "-I..", "-I../../../src/algo", "-pthread"]
        keys = closure("peer-N4-"+mode, peer, PEER, includes(d, flags + extra, units))
        check(not OLD.intersection(keys), "legacy dependency in peer N4")
        changes = [k for k in keys if k in old and digest(peer / k) != old[k]]
        print("  changed vs guarded", *changes)
        print("  peer-only", *sorted(set(keys) - old.keys()))


def controls(package, original, main):
    adapter = "26f05d49effd58661d66f21ab6c4b6599e680aeb"
    sums = package / "SHA256SUMS"
    check(digest(sums) == "8b50bfaf6697b4eba9130e26be4d03470ce9585477cb918ec3ada4f370c9bf33",
          "control package digest")
    for line in sums.read_text().splitlines():
        h, name = line.split()
        check(digest(package / name) == h, name)
    for arm in ["p4x-A", "p4x-A2", "p4x-H"]:
        check(digest(package / arm) == digest(original / arm), "research binary changed")
    check(digest(package / "main-cli") == digest(main / "build/kolmo"), "main CLI mismatch")
    for arm in ["p4x-C", "p4x-M"]:
        check(digest(package / arm) == digest(package / (arm+"2")), "control copy mismatch")
        check((package / (arm+".commit")).read_text().strip() == adapter, "control pin")
        symbols(arm, package / arm, ["kolmo_bwt_compress", "kolmo_sais_bwt_aux",
                                     "kolmo_lzp_compress", "kolmo_qlfc_decompress"], True)
    manifests = {"main": {}, "bridge": {}}
    for line in (package / "source.sha256").read_text().splitlines():
        h, file = line.split()
        prefix, path = file.split("/", 1)
        manifests[prefix][path] = h
    for group, revision in [("main", MAIN), ("bridge", adapter)]:
        _, blobs = tree(revision)
        entries = manifests[group]
        check(entries, group)
        for k, content in read(blobs, list(entries)).items():
            check(sha256(content).hexdigest() == entries[k], k)
        print("control inputs", group, revision[:8], len(entries))
    log = (package / "build.txt").read_text()
    given = re.findall(r"^([a-f0-9]{64})  main/build/libkolmo[.]a$", log, re.M)
    check(len(given) == 1, "archive hash")
    print("control archive", given[0], "matches inspection archive",
          given[0] == digest(main / "build/libkolmo.a"))


def production(main, installed):
    units = """src/kolmo.c src/algo/sais/sais.c src/algo/lzp.c src/algo/qlfc.c
        src/algo/srb.c src/algo/kbz2.c src/codecs/bwt_stream.c""".split()
    keys = closure("main-subset", main, MAIN, includes(main, ["-Isrc"], units))
    check(OLD.issubset(keys), "incomplete positive control")
    archive = main / "build/libkolmo.a"
    refs, definitions = defaultdict(set), {}
    for line in run("nm", "-g", archive).splitlines():
        if line.endswith(".o:"):
            obj = line[:-1]
        else:
            fields = line.split()
            if len(fields) >= 2 and re.match(r"^_(kolmo_(sais|lzp|qlfc|bsc|bwt)|srb|kbz2)_", fields[-1]):
                if fields[-2] == "U":
                    refs[obj].add(fields[-1])
                elif fields[-2] == "T":
                    definitions[fields[-1]] = obj
    print("archive", digest(archive))
    for caller, names in sorted(refs.items()):
        for callee in sorted({definitions[k] for k in names}):
            print("  edge", caller, callee, *sorted(k[1:] for k in names if definitions[k] == callee))
    check("_kolmo_sais_bwt_aux" in refs["kbz2.o"] and "_kbz2_encode" in refs["srb.o"], "missing SRB edge")
    check(digest(installed) == "5c116ba0adb839757a3bfbcd53c334df354e804ab5fd9b2281ee1163e26221a5",
          "installed control differs from the recovery audit")
    wanted = ["kolmo_sais_bwt_aux", "kolmo_lzp_compress", "kolmo_qlfc_decompress", "kolmo_bwt_decompress"]
    symbols("main", main / "build/kolmo", wanted + ["kbz2_encode"], True)
    symbols("installed-0.0.2", installed, wanted, True)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    for option in ("package", "guarded", "peer", "main", "installed", "controls"):
        parser.add_argument("--" + option, type=Path, required=True)
    args = parser.parse_args()
    libc = ctypes.CDLL(None)
    check(libc.pthread_set_qos_class_self_np(9, 0) == 0 and libc.qos_class_self() == 9,
          "requires macOS background QoS")
    print(run("cc", "--version").splitlines()[0])
    p4x(args.package.resolve())
    n4(args.guarded.resolve(), args.peer.resolve())
    production(args.main.resolve(), args.installed.resolve())
    controls(args.controls.resolve(), args.package.resolve(), args.main.resolve())
