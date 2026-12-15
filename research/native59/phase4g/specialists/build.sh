#!/bin/sh
# Run from repository root. Pass a private, empty scratch directory.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
w=$(cd "$1" && pwd)
cc=${CC:-cc}
base=8e2d15029a09eebb9060f473a774c944774304c8
if [ ! -d "$w/main" ]; then
    mkdir "$w/main"
    git archive "$base" src Makefile experimental.mk | tar xf - -C "$w/main"
fi
python3 -B "$here/overlay.py" "$w"
build="$w/main/build"
src="$w/main/src"
compile() {
    "$cc" -ffp-contract=off -I"$w" -I"$here" -I"$src" "$here/probe.c" "$@" -lm -lpthread
}
if [ "${2:-}" = sanitize ]; then
    make -j1 -C "$w/main" build/libkolmoarch-asan.a
    compile -DTRACED -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer "$build/libkolmoarch-asan.a" -o "$w/checked"
else
    make -j1 -C "$w/main" CFLAGS=-O2 build/libkolmo.a build/libkolmoarch.a
    compile -O2 "$build/libkolmo.a" -o "$w/stock"
    compile -DTRACED -O2 "$build/libkolmoarch.a" -o "$w/traced"
fi
