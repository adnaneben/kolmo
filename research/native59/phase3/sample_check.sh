#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
./build.sh "$tmp/sample" sample_test.c
"$tmp/sample" "$@"
P3_FLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DP3_CHAINS_FORCE_WIDE" ./build.sh "$tmp/san" sample_test.c
"$tmp/san"
if [ "${TSAN:-0}" = 1 ]; then
    P3_FLAGS="-O1 -g -fsanitize=thread" ./build.sh "$tmp/tsan" sample_test.c
    "$tmp/tsan"
fi
