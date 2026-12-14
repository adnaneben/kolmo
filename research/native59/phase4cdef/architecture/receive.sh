#!/bin/sh
# Read both Linux artifacts, or the Apple artifact. All are real producers.
set -eu
p=research/native59/phase4cdef
group=$1
checkout=$2
shift 2
pin=569061161275d4bf40fb8d5a78e2804c9eec4867
test "$(git -C "$checkout" rev-parse HEAD)" = "$pin"
git -C "$checkout" diff --quiet HEAD -- research/native59 src/algo
test -z "$(git -C "$checkout" ls-files --others -- research/native59 src/algo)"
sh "$p/build.sh"
python3 -B "$p/architecture/receive.py" read "$group" "$@"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT HUP INT TERM
d="$checkout/research/native59/phase4"
export P4_FLAGS='-O3 -ffp-contract=off'
"$d/build.sh" "$tmp/native" exercise.c
"$d/build.sh" "$tmp/scalar" exercise.c -DP4_SCALAR -DKLZP_NO_SIMD
for peer do
    echo "N4 verified source $(cat "$peer/n4/origin.txt")"
    "$tmp/native" read "$peer/n4/scalar.n4"
    "$tmp/scalar" read "$peer/n4/native.n4"
done
