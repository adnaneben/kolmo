#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=../../../build/p4b
sh build.sh suite frame_test.c
"$d/suite" large > "$d/frames.csv"
sh build.sh san frame_test.c -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie
ASAN_OPTIONS=detect_leaks=0 "$d/san" > "$d/san.csv"
head -n "$(wc -l < "$d/san.csv")" "$d/frames.csv" | cmp - "$d/san.csv"
