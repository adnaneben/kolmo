#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Read-only audit of a local commit. A clean run verifies inventory, never release readiness."""
import argparse
from collections import Counter
import csv
import hashlib
import io
from pathlib import Path
import re
import subprocess

from fixtures import legacy, scan

ROOT = Path(__file__).resolve().parents[4]
PIN = "78866c3dffe8de98220fe35a55bf26867d3a7978"
P4B = "research/native59/phase4b/"
MIRRORS = ("bindings/python/native/src/", "bindings/rust/native/src/")
LISTED = {"algo/lzp.c", "algo/qlfc.c", "algo/qlfc_model.h", "algo/qlfc_tables.h",
          "algo/rangecoder.h", "codecs/bwt.c", "codecs/bwt_stream.c"}
ATTRIBUTED = {"algo/lzp.h", "algo/qlfc.h", "codecs/bwt_stream.h"}
SAIS = {"algo/sais/sais.c", "algo/sais/sais.h"}
REVIEW = LISTED | ATTRIBUTED | SAIS


def check(condition, reason):
    if not condition:
        raise ValueError(reason)


def git(*args, data=None):
    return subprocess.check_output(["git", *args], cwd=ROOT, input=data)


def tree(rev):
    sha = git("rev-parse", "--verify", "--end-of-options", rev + "^{commit}").decode().strip()
    blobs = {}
    for item in git("ls-tree", "-rz", sha).split(b"\0"):
        if item:
            info, name = item.split(b"\t", 1)
            blobs[name.decode()] = info.split()[2].decode()
    return sha, blobs


def read(blobs, names):
    # Batch blob reads, including binary frames, without consulting the mutable worktree.
    keys = [blobs[name] for name in names]
    data = io.BytesIO(git("cat-file", "--batch", data="".join(k + "\n" for k in keys).encode()))
    result = {}
    for name, key in zip(names, keys):
        oid, kind, length = data.readline().decode().split()
        check(oid == key and kind == "blob", name)
        result[name] = data.read(int(length))
        check(data.read(1) == b"\n", name)
    return result


def under(blobs, prefix):
    return {k[len(prefix):]: v for k, v in blobs.items() if k.startswith(prefix)}


def inventory(blobs):
    core = under(blobs, "src/")
    expected = {k: v for k, v in core.items()
                if not k.startswith("experimental/") or Path(k).name.startswith("frontier_")}
    check(expected, "empty production tree")
    print("source", len(core), "binding subset", len(expected))
    for prefix in MIRRORS:
        actual = under(blobs, prefix)
        diff = [k for k in sorted(actual.keys() | expected.keys()) if actual.get(k) != expected.get(k)]
        check(not diff, prefix + " mismatches: " + repr(diff))
        print(prefix, len(actual), "exact blob matches")
    views = ["src/", *MIRRORS]
    for prefix in views:
        present = under(blobs, prefix)
        print(prefix, "review paths", len(REVIEW & present.keys()), "sais licence",
              "algo/sais/LICENSE" in present)
    for path in sorted(REVIEW | {"algo/sais/LICENSE", "algo/kbz2.c"}):
        print("blob", path, core.get(path, "absent"))
    checks = {"src/algo/kbz2.c": b"kolmo_sais_bwt_aux(",
              "src/algo/srb.c": b"kbz2_encode(",
              "Makefile": b"src/algo/sais/", "bindings/python/setup.py": b'"sais"',
              "bindings/rust/build.rs": b'"algo/sais"', "NOTICE": b"libsais"}
    sources = read(blobs, list(checks))
    for name, text in checks.items():
        lines = [str(i) for i, line in enumerate(sources[name].splitlines(), 1) if text in line]
        print("review", name, text.decode(), ",".join(lines) or "no match")
    docs = read(blobs, ["FORMAT.md", "VERSION", "packaging/homebrew/kolmo.rb"])
    print("version", docs["VERSION"].decode().strip())
    formula = docs["packaging/homebrew/kolmo.rb"]
    print("formula source", *[s.decode() for s in re.findall(rb'(?:url|sha256) "([^"]+)"', formula)])
    registry = docs["FORMAT.md"].split(b"### 8.1 ")[1].split(b"### 8.2 ")[0]
    for codec in (5, 18, 59):
        print("registry", codec, "present" if f"| {codec} |".encode() in registry else "unlisted")


def fixtures(blobs):
    names = sorted(k for k in blobs if k.startswith(("tests/", "fuzz/corpus/")) and k.endswith(".kolmo"))
    check(names, "missing frames")
    payloads = read(blobs, names)
    print("fixtures", len(names), "manifest sha256", hashlib.sha256(
        "".join(k + " " + blobs[k] + "\n" for k in names).encode()).hexdigest())
    counts, hits, skipped = Counter(), Counter(), []
    for name in names:
        try:
            uses = scan(payloads[name])
        except ValueError:
            skipped.append(name)
            continue
        counts.update(uses)
        for codec in (5, 18, 59):
            found = [(context, count) for (context, c), count in uses.items() if c == codec]
            if found:
                hits[codec] += 1
                print("affected", name, codec, *[f"{k}={v}" for k, v in sorted(found)])
    for codec in (5, 18, 59):
        print("files with codec", codec, hits[codec])
    print("contexts", *[f"{k}={v}" for k, v in sorted(sum_contexts(counts).items())])
    print("unparsed", len(skipped), *skipped)
    check(not skipped, "unresolved fixtures")
    path = "tests/legacy_frames.h"
    for ver, (codec, flag) in sorted(legacy(read(blobs, [path])[path]).items()):
        print("golden v%d codec %d tflag %d" % (ver, codec, flag))


def sum_contexts(counts):
    result = Counter()
    for (context, _), count in counts.items():
        result[context] += count
    return result


def heap(blobs):
    names = [P4B + "evidence/heap-" + kind + ".csv" for kind in ("agnostic", "planned")]
    data = read(blobs, names)
    old, new = [list(csv.DictReader(io.StringIO(data[name].decode()))) for name in names]
    check(len(old) == len(new) == 154, "heap trace length")
    changed = Counter()
    seen = set()
    for a, b in zip(old, new):
        key = tuple(b[f] for f in ("input", "policy", "encode_threads", "decode_threads"))
        check(key not in seen and key == tuple(a[f] for f in ("input", "policy", "encode_threads", "decode_threads")),
              "heap trace key mismatch")
        seen.add(key)
        for row in a, b:
            for phase in ("encode", "decode"):
                check(0 <= int(row[phase + "_peak"]) <= int(row[phase + "_bound"]), str(key))
        check(int(b["encode_bound"]) <= int(a["encode_bound"]), "increased bound")
        check(b["decode_bound"] == a["decode_bound"], "changed decode bound")
        changed["lower"] += b["encode_bound"] != a["encode_bound"]
        changed["positive_decode"] += int(b["decode_bound"]) > 0
        kind = b["input"]
        size = 32768 if kind == "smooth" else int(kind.split(":")[1])
        ref = 6 * size + (8 << 20)  # comparator, not the declared decode charge
        changed["above_old_enc_estimate"] += int(b["encode_bound"]) > ref
        changed["observed_heap_above_old_enc_estimate"] += int(b["encode_peak"]) > ref
    print("heap rows", len(new), *[f"{k}={v}" for k, v in sorted(changed.items())])
    for phase in ("encode", "decode"):
        row = max(new, key=lambda r: int(r[phase + "_bound"]) - int(r[phase + "_peak"]))
        print(phase, "largest bound minus observed heap", row["input"], "policy", row["policy"],
              "workers", row[phase + "_threads"], "bound", row[phase + "_bound"], "peak", row[phase + "_peak"])


def transform_limit():
    limit = 128 << 20
    # FORMAT §6.1 tflag 4. Keep the floor for non-multiples of eight.
    def maximum(n):
        return n + n // 8 + 16384
    last = ((limit - 16384 + 1) * 8 - 1) // 9
    check(maximum(last) <= limit < maximum(last + 1), "invalid transformed boundary")
    print("tflag4 max raw guaranteed to fit", last, "at next raw", maximum(last + 1),
          "at raw limit", maximum(limit))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rev", default=PIN)
    sha, blobs = tree(parser.parse_args().rev)
    print("commit", sha)
    inventory(blobs)
    fixtures(blobs)
    heap(blobs)
    transform_limit()
    print("Inventory only. Qualification remains open.")
