#!/bin/sh
# Reuse main's already-built library for the test-only reference functions.
set -eu
cd "$(dirname "$0")/../../.."
b=research/native59/phase4b
d=build/p4b
mkdir -p "$d"
make -s -j3 CFLAGS=-O1 build/libkolmo.a
cc -O3 -std=gnu11 -Itests/independence -Isrc "$b/adapter.c" "$b/inverse.c" "$b/sort.c" \
    tests/independence/impl_ref.c tests/independence/oracle.c tests/independence/inputs.c \
    tests/independence/conform.c build/libkolmo.a -lpthread -lm -o "$d/conform-final"
"$d/conform-final" --random 40
