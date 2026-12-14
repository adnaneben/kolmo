#!/bin/sh
# Run from research/native59/phase3. Other arguments are driver sources and flags.
set -eu
out=$1
shift
d=../../../src/algo
flags=${P3_FLAGS:--O3 -ffp-contract=off}
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -I. -I.. -I"$d" $flags \
    -pthread "$d/par.c" chains/chains.c filters.c pipeline.c model/model.c sort/sort.c ../rank.c ../compact.c \
    "$d"/klzp/klzp.c "$d"/krange/krange.c "$@" -o "$out"
