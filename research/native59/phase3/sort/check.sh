#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=../../../../src/algo
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for mode in optimized sanitized; do
    if [ "$mode" = optimized ]; then
        flags="-O3"
    else
        flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    fi
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror $flags -I"$d" sort.c test.c \
        "$d/ksa/ksa.c" "$d/kbwt/kbwt.c" -o "$tmp/test"
    "$tmp/test" "$@"
done
