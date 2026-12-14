#!/bin/sh
set -eu
cd "$(dirname "$0")"
q=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
rev=${1:-f6b161a98095a8775c3b1a36e0e7011625fdca81}
cd ../../../..
git archive "$rev" src/algo src/arch research/native59 > "$tmp/ref.tar"
tar xf "$tmp/ref.tar" -C "$tmp"
cd "$tmp/research/native59/phase4"
for v in default scalar; do
    P4_FLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
    if [ "$v" = scalar ]; then P4_FLAGS="$P4_FLAGS -DP4_SCALAR"; fi
    export P4_FLAGS
    python3 "$q"/idle.py sh build.sh "$tmp/test" -I../../../src "$q/n4-contract.c"
    python3 "$q"/idle.py "$tmp/test" > "$tmp/$v.txt"
    cat "$tmp/$v.txt"
done
cmp "$tmp/default.txt" "$tmp/scalar.txt"
