#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Exact replay on Darwin arm64 and translated x86_64. Never run during timing.
set -eu
cd "$(dirname "$0")/.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
idle() {
    if [ -n "${QUEUE_LOG:-}" ] && tail -1 "$QUEUE_LOG" | grep -q ' start '; then
        echo "timing queue active, defer" >&2
        exit 75
    fi
}
for arch in arm64 x86_64; do
    idle
    /usr/bin/arch -"$arch" /usr/bin/uname -m
    export P3_FLAGS="-O3 -arch $arch -ffp-contract=off"
    ./compare.sh > "$tmp/$arch.tsv"
    cmp "$tmp/$arch.tsv" results.tsv
    idle
    ./scale.sh > "$tmp/$arch-scale.tsv"
    cmp "$tmp/$arch-scale.tsv" scale.tsv
    shasum -a 256 "$tmp/$arch.tsv" "$tmp/$arch-scale.tsv"
    idle
    ./build.sh "$tmp/test" test.c
    file "$tmp/test"
    "$tmp/test"
done
