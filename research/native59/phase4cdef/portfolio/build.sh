#!/bin/sh
# Run from this directory with a separate integration root and fresh output.
set -eu
root=$1
out=$2
obj=$root/build/peer
set -- "$obj"/full.o
for f in "$obj"/research_*.o "$obj"/src_*.o "$obj"/tests_*.o; do
    case "$f" in *worker*) continue;; esac
    set -- "$@" "$f"
done
cc -std=c11 -O3 -Wall -Wextra -Werror -ffp-contract=off \
    -I"$root/research/native59/phase4cdef" portfolio.c driver.c "$@" -lpthread -o "$out/run"
for f do shasum -a 256 "$f" | sed 's| .*/|  |'; done > "$out/objects.sha256"
