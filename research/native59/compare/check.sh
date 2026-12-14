#!/bin/sh
# Untimed, reproducible size screen. TSV to stdout, summary to stderr.
set -eu
cd "$(dirname "$0")/../../.."
repo=${1:-../..}
rev=a17e897820d26f779a4a292ae178a443b9196d21
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=tests/independence
git -C "$repo" archive "$rev" "$d/inputs.c" "$d/indep.h" "$d/vectors/v1.txt" > "$tmp/frozen.tar"
tar -xf "$tmp/frozen.tar" -C "$tmp"
h="$tmp/$d"
"${CC:-cc}" -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -I"$h" -Isrc/algo -Iresearch/native59 \
    "$h/inputs.c" src/algo/ksa/ksa.c src/algo/kbwt/kbwt.c src/algo/klzp/klzp.c \
    src/algo/kqlfc/kqlfc.c src/algo/krange/krange.c research/native59/compact.c research/native59/rank.c research/native59/trial.c \
    research/native59/compare/sizes.c -o "$tmp/sizes" -lm
"$tmp/sizes" < "$h/vectors/v1.txt" > "$tmp/sizes.tsv"
cat "$tmp/sizes.tsv"
