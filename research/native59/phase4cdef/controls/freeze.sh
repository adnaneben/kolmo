#!/bin/sh
# Build from two pinned Git archives. Never run a timed cell or touch the input package.
set -eu
# Since 2026-12-16 this runs under the shared slot-and-log guard (devguard, finding B155-1);
# evidence committed before then was produced under phase4cdef/guard.py, which took no slot.
[ "$#" = 2 ] || { echo 'expected old-package-dir fresh-absolute-destination' >&2; exit 2; }
old=$(CDPATH='' cd "$1" && pwd -P)
case "$2" in /*) ;; *) exit 2 ;; esac
[ ! -e "$2" ] && [ ! -L "$2" ] || exit 2
cd "$(dirname "$0")/../../../.."
p=research/native59/phase4cdef
test -z "$(git status --porcelain -- "$p/controls" "$p/guard.py")" || exit 2
python3 -B research/native59/devguard/devguard.py nice -n 19 sh -eu -s -- "$old" "$2" "$p" <<'BUILD'
old=$1
out=$2
p=$3
main=8e2d15029a09eebb9060f473a774c944774304c8
adapter=$(git rev-parse HEAD)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
mkdir "$tmp/main" "$tmp/bridge"
git archive "$main" src Makefile experimental.mk tests/independence/inputs.c tests/independence/indep.h > "$tmp/main.tar"
git archive "$adapter" "$p/controls" "$p/guard.py" > "$tmp/bridge.tar"
tar xf "$tmp/main.tar" -C "$tmp/main"
tar xf "$tmp/bridge.tar" -C "$tmp/bridge"
cd "$tmp"
test -f bridge/"$p"/controls/driver.c
find main bridge -type f > files
LC_ALL=C sort files > sorted
python3 - <<'HASH' > source.sha256
from pathlib import Path
from hashlib import sha256
for p in Path("sorted").read_text().splitlines():
    print(sha256(Path(p).read_bytes()).hexdigest(),p,sep="  ")
HASH
shasum -a 256 -c source.sha256 >/dev/null
{
    echo "main=$main"
    echo "adapter=$adapter"
    echo "original=189f637392c3a23ee45e6ba3f54c48ef11b15787"
    uname -sm
    cc --version
    shasum -a 256 main.tar bridge.tar
    (cd main && env -i PATH="$PATH" HOME="$HOME" make -j1 CC=cc build/kolmo) &&
    CC=cc sh "bridge/$p/controls/link.sh" "$PWD/main" "$old" "$out" &&
    shasum -a 256 main/build/libkolmo.a
} > build.txt 2>&1 || { cat build.txt >&2; exit 2; }
cp source.sha256 build.txt "$out/"
cd "$out"
echo "$main" > main-cli.commit
for a in M M2 C C2; do echo "$adapter" > "p4x-$a.commit"; done
cmp p4x-A p4x-A2
cmp p4x-M p4x-M2
cmp p4x-C p4x-C2
shasum -a 256 -c binaries.sha256
shasum -a 256 p4x-* cell.sh main-cli main-cli.commit build.txt source.sha256 binaries.sha256 > SHA256SUMS
shasum -a 256 -c SHA256SUMS >/dev/null
shasum -a 256 SHA256SUMS
BUILD
