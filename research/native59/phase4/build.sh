#!/bin/sh
# Usage: ./build.sh /absolute/output <driver...> [compiler flags...]
set -eu
cd "$(dirname "$0")"
dest=$1
shift
d=../../../src/algo
p=../phase3
flags=${P4_FLAGS:--O3 -ffp-contract=off}
# shellcheck disable=SC2086
"${CC:-cc}" -std=c11 -Wall -Wextra -Werror -I. -I"$p" -I.. -I"$d" $flags -pthread \
    "$d/par.c" "$p/chains/chains.c" "$p/filters.c" pipeline.c "$p/model/model.c" \
    sort/sort.c inverse/inverse.c model/copies.c model/lagans.c ../rank.c ../compact.c \
    "$d/klzp/klzp.c" "$d/krange/krange.c" "$@" -o "$dest"
