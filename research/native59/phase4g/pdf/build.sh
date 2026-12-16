#!/bin/sh
# From repository root, under research/native59/devguard/devguard.py (was guard.py before 2026-12-16). The first argument is private scratch.
set -eu
p=research/native59/phase4g/pdf
w=${1:?absolute scratch path required}
export TMPDIR="$w"
mkdir -p "$w/main"
pin=8e2d15029a09eebb9060f473a774c944774304c8
git archive "$pin" src Makefile experimental.mk > "$w/main.tar"
tar xf "$w/main.tar" -C "$w/main"
make -C "$w/main" -j1 CC=cc build/libkolmo.a
python3 -B "$p/overlay.py" "$w"
flags="-O3 -ffp-contract=off -std=c11 -Wall -Wextra -Werror"
lib="$w/main/build/libkolmo.a"
cc $flags -I"$w/main/src" "$p/driver.c" "$lib" -lpthread -lm -o "$w/stock"
cc $flags -DOVERLAY -I"$p" -I"$w/main/src/algo" -I"$w/main/src" "$w/overlay.c" "$lib" -lpthread -lm -o "$w/probe"
