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

# The candidate supplies only the transform, so the conformance tool's
# hostile pass above has no codec stream to mutate and reports 0. The
# transform and P4B1 hostile pass runs here instead. Refuse a pass that
# mutated nothing or reported any failure.
hostile() {
    out=$("$@") || { printf '%s\n' "$out"; echo "hostile step failed" >&2; exit 1; }
    printf '%s\n' "$out"
    count=$(printf '%s\n' "$out" | sed -n 's/^hostile: \([0-9][0-9]*\) mutated streams, 0 failures$/\1/p')
    if [ -z "$count" ] || [ "$count" -eq 0 ]; then
        echo "hostile step mutated no streams" >&2
        exit 1
    fi
}
sh "$b/build.sh" p4b-hostile hostile.c
sh "$b/build.sh" p4b-hostile-asan hostile.c -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all
hostile ./build/p4b/p4b-hostile 300 40
ASAN_OPTIONS=detect_leaks=0
export ASAN_OPTIONS
hostile ./build/p4b/p4b-hostile-asan 120 40
