#!/bin/sh
set -eu
root=$1
out=$2
cc -std=c11 -O3 -Wall -Wextra -Werror -I"$root/research/native59/phase4cdef" \
    portfolio.c failure_test.c -o "$out/failure"
"$out/failure" > "$out/failure.log"
