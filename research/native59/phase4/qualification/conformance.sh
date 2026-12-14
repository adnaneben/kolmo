#!/bin/sh
# Run in the Phase 4 checkout, with the merged #149 commit accessible locally.
set -eu
cd "$(dirname "$0")"
q=$PWD
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
cd ../../../..
d=tests/independence
rev=ea9aeaf7bd9121b7c289b03cf88e968b68f171e2
git archive "$rev" "$d" > "$tmp/reference.tar"
tar xf "$tmp/reference.tar" -C "$tmp"
h="$tmp/$d"
awk '$1=="input" || $1=="sa" || $1=="bwt" || ($1=="c18" && $3=="set=0")' "$h/vectors/v1.txt" > "$tmp/slots"
grep -q '^c18 ' "$tmp/slots"
cd research/native59/phase3
export P3_FLAGS="-O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all"
python3 "$q"/idle.py sh build.sh "$tmp/test" -D_POSIX_C_SOURCE=200809L -DINDEP_NO_REF -I"$h" \
    "$h"/conform.c "$h"/inputs.c "$h"/oracle.c "$q"/conformance.c \
    ../../../src/algo/ksa/ksa.c ../../../src/algo/kbwt/kbwt.c
python3 "$q"/idle.py "$tmp/test" --vectors "$tmp/slots" --quick --random 12 --hostile 10 > "$tmp/log"
cat "$tmp/log"
grep -q '^hostile: 400 mutated streams, 0 failures' "$tmp/log"
