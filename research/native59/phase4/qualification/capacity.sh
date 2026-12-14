#!/bin/sh
set -eu
cd "$(dirname "$0")"
q=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd ../../phase3
for test in opt san; do
    P3_FLAGS="-O3"
    if [ "$test" = san ]; then P3_FLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"; fi
    export P3_FLAGS
    python3 "$q"/idle.py sh build.sh "$tmp/$test" -I../../../src "$q/capacity.c"
    python3 "$q"/idle.py "$tmp/$test" > "$tmp/$test.txt"
    cat "$tmp/$test.txt"
done
cmp "$tmp/opt.txt" "$tmp/san.txt"
