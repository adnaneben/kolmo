#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
b=research/native59/phase4b
src="$b/sort.c $b/inverse.c"
make -s -B INDEP_IMPL="$b/adapter.c" INDEP_SRC="$src" CC=cc CFLAGS="-O3 -std=c11 -D_GNU_SOURCE" \
    SANFLAGS="-O1 -g -D_GNU_SOURCE -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie" \
    build/indep-conform build/indep-conform-asan
./build/indep-conform --random 40
ASAN_OPTIONS=detect_leaks=0 ./build/indep-conform-asan --quick --random 25 --hostile 6
