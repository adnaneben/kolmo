#!/bin/sh
set -eu
cd "$(dirname "$0")"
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
cc_test() {
    guard
    "${CC:-cc}" -std=c11 -Wall -Wextra -Werror -I. -I../../phase3/model "$@"
}
run() {
    guard
    "$@"
}
model=../../phase3/model
python3 materialize.py "$tmp/model.c"
cc_test -O2 profile.c ../../phase3/sort/sort.c -o "$tmp/profile"
run "$tmp/profile" > "$tmp/operations.tsv"
cmp operations.tsv "$tmp/operations.tsv"
cc_test -O3 "$model/model.c" "$model/test.c" -o "$tmp/reference"
run "$tmp/reference" "${1:-}" > "$tmp/expected"
cc_test -O3 "$model/model.c" frames.c -o "$tmp/frames"
run "$tmp/frames" > "$tmp/frozen.bin"
printf 'Frozen '
cat "$tmp/expected"
trial() {
    name=$1
    shift
    printf '%s ' "$name"
    cc_test "$@" test.c -o "$tmp/queue"
    run "$tmp/queue"
    cc_test "$@" "$tmp/model.c" "$model/test.c" -o "$tmp/test"
    run "$tmp/test" "$scope" > "$tmp/result"
    cmp "$tmp/result" "$tmp/expected"
    cat "$tmp/result"
    cc_test "$@" "$tmp/model.c" frames.c -o "$tmp/frames"
    run "$tmp/frames" > "$tmp/candidate.bin"
    cmp "$tmp/frozen.bin" "$tmp/candidate.bin"
    echo "204 exact frames and round trips passed"
}
scope=${1:-}
trial native -O3 -DP4_QUEUE_SIMD=1
trial min32 -O3 -DP4_QUEUE_SIMD=1 -DP4_QUEUE_MIN_LIVE=32
trial portable -O3 -DP4_QUEUE_SIMD=0
trial sanitized -DP4_QUEUE_SIMD=1 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
if [ "$(uname -sm)" = "Linux x86_64" ] && [ -r /proc/cpuinfo ]; then
    for target in avx2 avx512bw; do
        if grep -qw "$target" /proc/cpuinfo; then
            trial "$target" -m"$target" -O3 -DP4_QUEUE_SIMD=1
        fi
    done
fi
if [ "$(uname -sm)" = "Darwin arm64" ]; then
    if arch -x86_64 /usr/bin/true 2>/dev/null; then
        trial translated -arch x86_64 -msse2 -O3 -DP4_QUEUE_SIMD=1
    else
        echo "No Rosetta, skipped translated x86-64"
    fi
    for target in avx2 avx512bw; do
        cc_test -arch x86_64 -m"$target" -O3 -DP4_QUEUE_SIMD=1 -c "$tmp/model.c" -o "$tmp/$target.o"
        cc_test -arch x86_64 -m"$target" -O3 -DP4_QUEUE_SIMD=1 -c test.c -o "$tmp/$target-test.o"
        echo "$target compile only"
    done
fi
