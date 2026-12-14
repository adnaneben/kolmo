#!/bin/sh
set -eu
cd "$(dirname "$0")"
d=../../../build/p4b
sh build.sh heap frame_test.c heap_probe.c -DCHECK_HEAP -fno-builtin \
    -Wl,--wrap=malloc,--wrap=calloc,--wrap=free
"$d/heap" large > "$d/heap-frames.csv" 2> "$d/heap.log"
cmp "$d/heap-frames.csv" evidence/final-threads.csv
tail -1 "$d/heap.log" >&2
echo 'input,policy,encode_threads,encode_bound,encode_peak,decode_threads,decode_bound,decode_peak'
sed '$d' "$d/heap.log"
