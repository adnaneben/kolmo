#!/bin/sh
# Run from the root of an existing checkout. All writes go under build/.
set -eu
D=$PWD/research/phase4/gif
ROOT=$PWD
BASE=8e2d15029a09eebb9060f473a774c944774304c8
mkdir -p build
work=$(mktemp -d "$PWD/build/gif-build.XXXXXXXX")
git archive "$BASE" Makefile experimental.mk src > "$work/source.tar"
(cd "$work" && tar -xf source.tar)
(
    cd "$work"
    "$D"/guard.sh make -j1 ARCH= build/kolmo
    cp build/kolmo "$ROOT/build/base"
    patch -p1 < "$D/gif.patch"
    # A tarball and a patch can share timestamps, especially on fast systems.
    "$D"/guard.sh make -B -j1 ARCH= build/kolmo
    cp build/kolmo "$ROOT/build/candidate"
    "$D"/guard.sh cc -g -O1 -Isrc -fsanitize=address,undefined -fno-sanitize-recover=all \
        "$D/layout.c" src/algo/srb.c src/algo/klzw.c build/libkolmo.a -lm -lpthread -o "$ROOT/build/check-layout"
)
printf '%s\n' "$BASE" > build/base.commit
printf '%s + %s\n' "$BASE" "$(git rev-parse HEAD:research/phase4/gif/gif.patch)" > build/candidate.commit
(cd build && shasum -a 256 base candidate check-layout > SHA256SUMS)
