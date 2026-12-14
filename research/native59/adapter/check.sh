#!/bin/sh
# Scalar conformance with the frozen PR #149 harness, independent of vendor code.
set -eu
cd "$(dirname "$0")/../../.."
repo=${1:-../..}
rev=a17e897820d26f779a4a292ae178a443b9196d21
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=tests/independence
git -C "$repo" archive "$rev" "$d/indep.h" "$d/conform.c" "$d/inputs.c" \
    "$d/oracle.c" "$d/vectors_common.h" "$d/vectors/v1.txt" > "$tmp/harness.tar"
tar -xf "$tmp/harness.tar" -C "$tmp"
h="$tmp/$d"
"${CC:-cc}" -O2 -std=c11 -D_POSIX_C_SOURCE=200809L -DINDEP_NO_REF \
    -I"$h" -Isrc/algo "$h/conform.c" "$h/inputs.c" "$h/oracle.c" \
    src/algo/ksa/ksa.c src/algo/kbwt/kbwt.c research/native59/adapter/candidate.c \
    -o "$tmp/conform" -lm
# Only input, SA and BWT records are relevant to these three entry points.
awk '$1=="input" || $1=="sa" || $1=="bwt"' "$h/vectors/v1.txt" > "$tmp/stages.txt"
grep -q '^sa ' "$tmp/stages.txt"
grep -q '^bwt ' "$tmp/stages.txt"
"$tmp/conform" --vectors "$tmp/stages.txt" --quick --random 12 --hostile 1
