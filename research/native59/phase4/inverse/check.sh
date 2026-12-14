#!/bin/sh
set -eu
cd "$(dirname "$0")"
algo=../../../../src/algo
p3=../../phase3/chains
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
guard() {
    for log in "$HOME"/Kolmo-Reviews/review-*/evidence/quiet-window.log; do
        if test -f "$log" && tail -1 "$log" | grep -q ' start '; then
            echo "Exclusive queue active, holding checks" >&2
            exit 75
        fi
    done
}
build() {
    guard
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -I"$algo" -I"$p3" "$@" \
        "$algo/par.c" "$algo/kbwt/kbwt.c" "$algo/ksa/ksa.c" "$p3/chains.c" inverse.c \
        "$tmp/oracle.c" -o "$tmp/test"
}
# Reuse the independent Phase 3 suffix and endpoint oracle without
# recompiling its reference implementation with different symbols.
sed -e 's/p3_chain_inverse/p4_chain_inverse/g' -e 's/p3_chain_bytes/p4_chain_bytes/g' \
    -e '/#include "chains.h"/a\
#include "inverse.h"
' "$p3/test.c" > "$tmp/oracle.c"
build -O3 -I.
guard
"$tmp/test" --parallel "${1:-}"
build -O1 -I. -g -fsanitize=address,undefined -fno-sanitize-recover=all -DP4_INVERSE_FORCE_WIDE
guard
"$tmp/test" --parallel
if test "${TSAN:-0}" = 1; then
    build -O1 -I. -g -fsanitize=thread
    guard
    "$tmp/test" --parallel
fi

differential() {
    guard
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -I"$algo" "$@" \
        "$algo/par.c" "$p3/chains.c" "$p3/../sort/sort.c" inverse.c pair.c \
        differential.c -o "$tmp/diff"
}
differential -O3
guard
"$tmp/diff" "${1:-}"
differential -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DP4_INVERSE_FORCE_WIDE
guard
"$tmp/diff"
if test "${TSAN:-0}" = 1; then
    differential -O1 -g -fsanitize=thread
    guard
    "$tmp/diff"
fi
# In the pair variant step=1 falls back to the one-byte implementation.
# Other steps use the pair dictionary even for the smallest blocks.
guard
sed -e 's/p4_chain_/p4_pair_/g' -e 's/"inverse.h"/"pair.h"/' \
    -e 's/(1u<<29)+17408/(1u<<29)+16*4*65792+786440/' \
    "$tmp/oracle.c" > "$tmp/pair_oracle.c"
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -I"$algo" -I"$p3" -I. -O3 \
    "$algo/par.c" "$algo/kbwt/kbwt.c" "$algo/ksa/ksa.c" "$p3/chains.c" inverse.c pair.c \
    "$tmp/pair_oracle.c" -o "$tmp/pair_oracle"
guard
"$tmp/pair_oracle" --parallel
if test "${ROSETTA:-0}" = 1; then
    differential -O3 -arch x86_64
    guard
    "$tmp/diff"
fi
