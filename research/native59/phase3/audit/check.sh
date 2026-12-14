#!/bin/sh
set -eu
cd "$(dirname "$0")/../../../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=research/native59
set --
if [ "${PHASE3:-1}" = 1 ]; then
    s=${SORT_DIR:-$d/phase3/sort}
    c=${CHAINS_DIR:-$d/phase3/chains}
    set -- -DAUDIT_PHASE3 -I"$s" -I"$c" "$s/sort.c" "$c/chains.c" src/algo/par.c -pthread
fi
for build in normal wide; do
    flags="-O2"
    if [ "$build" = wide ]; then
        flags="-O1 -DN59_FORCE_WIDE -DP3_CHAINS_FORCE_WIDE -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -Isrc/algo -I"$d" \
        src/algo/ksa/ksa.c src/algo/ksa/alternative/refine.c src/algo/kbwt/kbwt.c \
        "$@" "$d/compact.c" "$d/phase3/audit/bijection.c" -o "$tmp/bijection"
    "$tmp/bijection"
done
