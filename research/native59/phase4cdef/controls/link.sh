#!/bin/sh
# Run only against a clean archive of the pin made in freeze.sh.
set -eu
tree=$1
old=$2
out=$3
cc=${CC:-cc}
here=$(CDPATH='' cd "$(dirname "$0")" && pwd -P)
mkdir "$out"
(
    cd "$old"
    test "$(shasum -a 256 SHA256SUMS | cut -d' ' -f1)" = a8d9e5312ca103c9c713732694e6694ed53fdcb6934cdec49db4d43b11263748
    shasum -a 256 -c SHA256SUMS >/dev/null
    cp p4x-A p4x-A2 p4x-H p4x-A.commit p4x-A2.commit p4x-H.commit "$out/"
)
cp "$tree/build/kolmo" "$out/main-cli"
for arm in M C; do
    case "$arm" in M) id=9 ;; C) id=18 ;; esac
    "$cc" -std=c11 -O3 -Wall -Wextra -Werror -ffp-contract=off -DTRACK="$id" \
        -I"$tree/src" -I"$tree/tests/independence" "$here/driver.c" \
        "$tree/tests/independence/inputs.c" "$tree/build/libkolmo.a" \
        -Wl,-dead_strip -lpthread -lm -o "$out/p4x-$arm"
    cp "$out/p4x-$arm" "$out/p4x-${arm}2"
done
cp "$here/cell.sh" "$out/cell.sh"
cd "$out"
chmod 555 cell.sh main-cli p4x-M p4x-M2 p4x-C p4x-C2
shasum -a 256 p4x-A p4x-A2 p4x-H p4x-M p4x-M2 p4x-C p4x-C2 main-cli cell.sh > binaries.sha256
