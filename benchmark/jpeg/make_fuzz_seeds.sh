#!/bin/sh
# Seeds of fuzz/fuzz_kjpg.c from a directory of small JPEG files (tests/jpeg):
#   benchmark/jpeg/make_fuzz_seeds.sh <kjpg_tool> <jpeg dir> <out dir>
# For every file of at most 16 KiB: j_<name> = mode byte 1 + the file (encode and round trip), and, when kjpg codes it,
# s_<name> = mode byte 0 + the file size (3 bytes, little-endian) + the kjpg stream (decode).
set -e
tool=$1; src=$2; out=$3; mkdir -p "$out"
for f in "$src"/*.jpg; do
    n=$(wc -c < "$f"); [ "$n" -le 16384 ] || continue
    b=$(basename "$f" .jpg)
    { printf '\001'; cat "$f"; } > "$out/j_$b"
    if "$tool" c "$f" "$out/tmp.kjp" 2>/dev/null; then
        { printf "$(printf '\\000\\%03o\\%03o\\%03o' $((n & 255)) $((n >> 8 & 255)) $((n >> 16 & 255)))"; cat "$out/tmp.kjp"; } > "$out/s_$b"
    fi
    rm -f "$out/tmp.kjp"
done
ls "$out" | wc -l
