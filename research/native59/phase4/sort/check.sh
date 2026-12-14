#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=../../../../src/algo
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
for mode in optimized sanitized; do
    if [ "$mode" = optimized ]; then
        flags="-O3"
    else
        flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    guard
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -I"$d" sort.c ../../phase3/sort/test.c \
        "$d/ksa/ksa.c" "$d/kbwt/kbwt.c" -o "$tmp/test"
    guard
    "$tmp/test" "$@" >&2
    if [ "${1:-}" = "--tiny" ]; then continue; fi
    guard
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -Dp3_sort=frozen_sort \
        -Dp3_sort_bytes=frozen_bytes -Dp3_sort_sampled=frozen_sampled \
        -c ../../phase3/sort/sort.c -o "$tmp/frozen.o"
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -DP4_SORT_AUDIT \
        sort.c differential.c "$tmp/frozen.o" -o "$tmp/diff"
    guard
    "$tmp/diff" > "$tmp/$mode.tsv"
done
if [ "${1:-}" != "--tiny" ]; then
    cmp "$tmp/optimized.tsv" "$tmp/sanitized.tsv"
    cat "$tmp/optimized.tsv"
fi
