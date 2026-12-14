#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
for build in opt san; do
    flags="-O3"
    if [ "$build" = san ]; then
        flags="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -DKLZP_NO_SIMD -DN59_FORCE_WIDE"
    fi
    P3_FLAGS="$flags" ./build.sh "$tmp/test" test.c
    "$tmp/test" "$@" > "$tmp/$build"
done
cmp "$tmp/opt" "$tmp/san"
cat "$tmp/opt"
