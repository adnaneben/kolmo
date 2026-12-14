#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=../../../../src/algo
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build() {
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -I"$d" "$@" \
        "$d/par.c" "$d/kbwt/kbwt.c" "$d/ksa/ksa.c" chains.c test.c -o "$tmp/test"
}
build -O3
"$tmp/test" "$@"
build -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DP3_CHAINS_FORCE_WIDE
"$tmp/test" "${1:-}"
if [ "${TSAN:-0}" = 1 ]; then
    build -O1 -g -fsanitize=thread
    "$tmp/test" --parallel
fi
