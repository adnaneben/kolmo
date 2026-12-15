#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
set -eu
d=$1
p=research/native59
h=$p/phase4g/h
m=$p/phase4c/model
b=$d/p4x
cc=${CC:-cc}
flags="-O3 -std=c11 -ffp-contract=off -Wall -Wextra -Werror"
test "$(shasum -a 256 "$m/model.c" | cut -d' ' -f1)" = 35364bd0b10575ddcefcc1bc68df69b02807086c0e78a46a24623135b2cbd663
$cc $flags -I"$d/main/src" "$h/control.c" "$d/main/build/libkolmo.a" \
    -lpthread -lm -o "$d/control"
$cc $flags -Itests/independence -c "$h/worker.c" -o "$d/worker.o"
set -- "$b"/research_native59_phase4b_*.o "$b"/research_native59_phase4c_transform_*.o \
    "$b"/research_native59_phase4cdef_exchange.c.o "$b"/research_native59_phase4[ef]_*.o \
    "$b"/src_*.o "$b"/tests_*.o "$d"/worker.o
$cc "$@" "$b/ref.o" "$b/research_native59_phase4c_model_model.c.o" -lpthread -o "$d/A"
cp "$d/A" "$d/A2"
for arm in H compact sparse; do
    a="$d/$arm"
    mkdir -p "$a"
    cp "$m/model.c" "$m/selftest.c" "$h/compact.h" "$a/"
    if [ "$arm" != H ]; then patch -s -d "$a" -p0 < "$h/compact.patch"; fi
    if [ "$arm" = sparse ]; then patch -s -d "$a" -p0 < "$h/sparse.patch"; fi
    python3 -B "$h/probe.py" "$a/model.c" > "$a/probe.c"
    $cc $flags -I"$m" "$a/probe.c" "$@" "$b/full.o" -lpthread -o "$a/count"
    $cc $flags -I"$m" "$a/model.c" "$@" "$b/full.o" -lpthread -o "$a/plain"
done
