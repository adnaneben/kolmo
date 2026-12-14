#!/usr/bin/env python3
# SPDX-License-Identifier: Apache-2.0
"""Inspect trusted local distribution archives without extracting or running them."""
import argparse
from collections import Counter
import hashlib
from pathlib import Path
import re
import tarfile
import zipfile

from audit import MIRRORS, PIN, REVIEW, check, read, tree, under

MARKERS = re.compile(rb"libsais|libbsc|bsc_|Grebnov|cubwt|kolmo_sais", re.I)
BINARY = (".so", ".dylib", ".a", ".o", ".dll", ".pyd", ".exe")
FIELDS = ("files", "review_src", "sais_license", "notice", "marker", "binary", "binary_marker",
          "source_same", "source_changed", "source_missing", "source_extra")


def members(path):
    if path.suffix == ".whl":
        with zipfile.ZipFile(path) as archive:
            for entry in archive.infolist():
                if not entry.is_dir():
                    yield entry.filename, archive.read(entry)
    else:
        with tarfile.open(path, "r:*") as archive:
            for entry in archive:
                if entry.isfile():
                    with archive.extractfile(entry) as stream:
                        yield entry.name, stream.read()


def inspect(entries, prefix, expected):
    counts, seen = Counter(), set()
    for name, data in entries:
        counts["files"] += 1
        counts["notice"] += Path(name).name == "NOTICE"
        source = ("/" + name).rpartition("/src/")[2]
        counts["review_src"] += source in REVIEW
        counts["sais_license"] += source == "algo/sais/LICENSE"
        marker = bool(MARKERS.search(data))
        counts["marker"] += marker
        if name.endswith(BINARY):
            counts["binary"] += 1
            counts["binary_marker"] += marker
        # Packages have a single versioned root. Ignore crate src/lib.rs and
        # keep Homebrew's top-level src/ distinct from both mirrors.
        relative = name.partition("/")[2]
        if not prefix or not relative.startswith(prefix):
            continue
        key = relative[len(prefix):]
        check(key not in seen, "duplicate archived source path")
        seen.add(key)
        if key not in expected:
            counts["source_extra"] += 1
        elif expected[key] == data:
            counts["source_same"] += 1
        else:
            counts["source_changed"] += 1
    counts["source_missing"] = len(set(expected) - seen)
    return counts


def report(rev, paths):
    sha, blobs = tree(rev)
    formula = read(blobs, ["packaging/homebrew/kolmo.rb"])["packaging/homebrew/kolmo.rb"]
    brew = re.search(rb'\bsha256 "([0-9a-f]{64})"', formula).group(1).decode()
    sources = {}
    for prefix in ("src/", *MIRRORS):
        names = [prefix + path for path in under(blobs, prefix)]
        sources[prefix] = under(read(blobs, names), prefix)
    distinct = {}
    for path in set(paths):
        digest = hashlib.sha256(path.read_bytes()).hexdigest()
        distinct.setdefault((path.name, digest), []).append(path)
    print("# comparison commit", sha)
    print("filename", "sha256", "copies", "matches_formula", *FIELDS, sep="\t")
    for (name, digest), items in sorted(distinct.items()):
        if name.endswith(".whl"):
            prefix, expected = None, {}
        elif name.endswith(".crate"):
            prefix, expected = "native/src/", sources[MIRRORS[1]]
        elif name.startswith("kolmoc-"):
            prefix, expected = "native/src/", sources[MIRRORS[0]]
        else:
            prefix, expected = "src/", sources["src/"]
        counts = inspect(members(items[0]), prefix, expected)
        print(name, digest, len(items), int(brew == digest), *(counts[k] for k in FIELDS), sep="\t")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--rev", default=PIN)
    parser.add_argument("archives", nargs="+", type=Path)
    args = parser.parse_args()
    report(args.rev, args.archives)
