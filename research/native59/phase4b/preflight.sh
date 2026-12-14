#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=../../../build/p4b
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
sh build.sh worker cell.c
cp "$d/worker" "$d/worker-aa"
cmp "$d/worker" "$d/worker-aa"
raw=../../../tests/v12/r0.0.2/in/mixed.bin
for policy in 0 1 2 3 4 5; do
    "$d/worker" prep enc "$policy" 1 "$raw" "$tmp/$policy"
    "$d/worker-aa" check enc "$policy" 4 "$raw" "$tmp/$policy"
    "$d/worker" check dec "$policy" 10 "$raw" "$tmp/$policy"
    (cd "$tmp" && shasum -a 256 "$policy")
done
