#!/bin/sh
# Copy the native core (src; every coder is Kolmo's own) into the Python package so the sdist and wheels
# are self-contained, with the licence files they must carry (LICENSE, NOTICE and libsais's licence, which
# setuptools picks up as licence files next to setup.py). Run after changing ../../src, ../../LICENSE or
# ../../NOTICE, then commit native/, LICENSE, NOTICE and LICENSE-libsais.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
dst="$here/native"
rm -rf "$dst"; mkdir -p "$dst"
cp -R "$root/src" "$dst/src"
# research tools are not part of the library: keep only the frontier sources kolmo.c can include (-DKOLMO_FRONTIER)
find "$dst/src/experimental" -type f ! -name 'frontier_*' -delete
# licence files: LICENSE and NOTICE, and libsais's licence while src/algo/sais is in the tree
cp "$root/LICENSE" "$root/NOTICE" "$here/"
if [ -f "$root/src/algo/sais/LICENSE" ]; then cp "$root/src/algo/sais/LICENSE" "$here/LICENSE-libsais"
else rm -f "$here/LICENSE-libsais"; fi
echo "synced native/, LICENSE and NOTICE from $root"
