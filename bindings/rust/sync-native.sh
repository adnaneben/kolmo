#!/bin/sh
# Copy the native core (src; every coder is Kolmo's own) into the crate so the published
# crate is self-contained, with the licence files it must carry (LICENSE, NOTICE and
# libsais's licence). Run this after updating anything under ../../src, ../../LICENSE or
# ../../NOTICE, then commit bindings/rust/native/, LICENSE, NOTICE and LICENSE-libsais.
# crates.io cannot reach files outside the crate directory, so the crate carries its own copy.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
dst="$here/native"
rm -rf "$dst"
mkdir -p "$dst"
cp -R "$root/src"    "$dst/src"
# research tools are not part of the library: keep only the frontier sources kolmo.c can include (-DKOLMO_FRONTIER)
find "$dst/src/experimental" -type f ! -name 'frontier_*' -delete
# licence files: LICENSE and NOTICE, and libsais's licence while src/algo/sais is in the tree
cp "$root/LICENSE" "$root/NOTICE" "$here/"
if [ -f "$root/src/algo/sais/LICENSE" ]; then cp "$root/src/algo/sais/LICENSE" "$here/LICENSE-libsais"
else rm -f "$here/LICENSE-libsais"; fi
echo "synced native/, LICENSE and NOTICE from $root"
