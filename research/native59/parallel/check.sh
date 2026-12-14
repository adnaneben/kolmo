#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
build() {
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -pthread -Isrc/algo "$@" \
        src/algo/par.c src/algo/ksa/ksa.c src/algo/kbwt/kbwt.c \
        research/native59/parallel/forward.c research/native59/parallel/test.c -o "$tmp/test"
    "$tmp/test"
}
build -O3
build -O3 -DN59_PORTABLE
build -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
if [ "${TSAN:-0}" = 1 ]; then
    build -O1 -g -fsanitize=thread
fi
