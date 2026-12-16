#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Run via research/native59/devguard/devguard.py at repository root (was guard.py before 2026-12-16). Only the new disjoint-call primitive.
set -eu
k=$PWD/research/native59/phase4g/k
d=$PWD/research/native59/phase4d
old=$PWD/research/native59/phase4cdef/krans-pack
work=$(mktemp -d /tmp/kolmo-krans-tsan.XXXXXXXX)
trap 'rm -rf "$work"' EXIT
export TMPDIR="$work"
test "$(git hash-object src/algo/krans.c)" = ba1349a0d9eab4893fd8e7c53da922145afe1ab3
python3 -B "$k/generate.py" "$work"
build() {
    "${CC:-cc}" -std=gnu11 -O1 -g -fno-omit-frame-pointer -fsanitize=thread \
        -Wall -Wextra -Werror -ffp-contract=off -Isrc -Isrc/algo -Itests/independence \
        -I"$d" -I"$k" -I"$work" "$@"
}
build -DD4_TRACE -include "$d/probe.h" -c src/algo/krans.c -o "$work/stock.o"
build -DD4_TRACE -include "$d/probe.h" -c "$k/exact.c" -o "$work/exact.o"
build "$old/concurrent.c" "$work/stock.o" "$work/exact.o" "$d/probe.c" \
    tests/independence/inputs.c -lpthread -o "$work/concurrent"
TSAN_OPTIONS=halt_on_error=1 "$work/concurrent" > "$work/race.csv"
cmp "$old/concurrent.csv" "$work/race.csv"
cat "$work/race.csv"
