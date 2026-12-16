#!/bin/sh
# Freeze from an integrated, committed checkout. Never execute codec cells here.
set -eu
# Since 2026-12-16 this runs under the shared slot-and-log guard (devguard, finding B155-1);
# evidence committed before then was produced under phase4cdef/guard.py, which took no slot.
[ "$#" = 1 ] || exit 2
case "$1" in /*) ;; *) echo 'need a fresh absolute output directory' >&2; exit 2;; esac
[ ! -e "$1" ] && [ ! -L "$1" ] || exit 2
cd "$(dirname "$0")/../../../.."
i=research/native59/phase4cdef
test -z "$(git status --porcelain -- research/native59 src/algo src/arch tests/independence)" ||
    { echo 'commit all candidate and adapter sources first' >&2; exit 2; }
# The guard monitors the full build. Clone only committed inputs into a
# private temporary directory and refuse to reuse any existing package.
python3 -B research/native59/devguard/devguard.py nice -n 19 sh -eu -s -- "$1" "$i" <<'BUILD'
out=$1
i=$2
m=$i/measurement
rev=$(git rev-parse HEAD)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/tree"
git archive "$rev" research/native59 src/algo src/arch tests/independence > "$tmp/source.tar"
tar xf "$tmp/source.tar" -C "$tmp/tree"
cd "$tmp/tree"
test -f "$m/driver.c" && test -f "$i/exchange.c"
# A superset of dependencies includes the complete candidate C/header set.
find research/native59 src/algo src/arch tests/independence -type f \
    \( -name '*.c' -o -name '*.h' -o -name '*.sh' -o -name 'guard.py' \) > "$tmp/files"
LC_ALL=C sort "$tmp/files" > "$tmp/sorted"
python3 - "$tmp/sorted" > "$tmp/source.sha256" <<'HASH'
import hashlib
from pathlib import Path
import sys
for path in Path(sys.argv[1]).read_text().splitlines():
    print(hashlib.sha256(Path(path).read_bytes()).hexdigest(), path, sep="  ")
HASH
shasum -a 256 -c "$tmp/source.sha256" >/dev/null
{
    echo "$rev"
    uname -sm
    "${CC:-cc}" --version
    echo "CC=${CC:-cc}"
    P4X_BUILD=objects sh -x "$i/build.sh" &&
    sh -x "$m/link.sh" "$PWD" "$PWD/objects" "$out"
} > "$tmp/build.txt" 2>&1 || { cat "$tmp/build.txt" >&2; exit 2; }
cp "$tmp/build.txt" "$tmp/source.sha256" "$out/"
cd "$out"
for arm in A A2 G H; do echo "$rev" > "p4x-$arm.commit"; done
cmp p4x-A p4x-A2
shasum -a 256 -c binaries.sha256
shasum -a 256 p4x-A p4x-A2 p4x-G p4x-H cell.sh *.commit binaries.sha256 \
    build.txt source.sha256 > SHA256SUMS
shasum -a 256 -c SHA256SUMS
shasum -a 256 SHA256SUMS
BUILD
