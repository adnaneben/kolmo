#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane GT): new file, a probe. Encoder instructions retired and wall at T threads (default 4), policy
# P (default 9, mix), for each input and each binary, REPS rounds (default 3) with the binaries alternated (forward,
# reverse, ...); prints one line per (input, binary): the median instructions and wall, and load1 at the start.
# Development numbers (instruction counts of threads that spin depend on timing; hence medians).
#   sh x4.sh "BIN1 BIN2 ..." INPUT...
set -eu
bins=$1; shift
T=${T:-4}; P=${P:-9}; REPS=${REPS:-3}
o=${TMPDIR:-/tmp}/gt_x4_$$
for f in "$@"; do
    load=$(sysctl -n vm.loadavg | awk '{print $2}')
    rm -f "$o".*
    r=0
    while [ $r -lt "$REPS" ]; do
        list=$bins
        [ $((r % 2)) = 1 ] && list=$(echo "$bins" | tr ' ' '\n' | tail -r | tr '\n' ' ')
        for b in $list; do
            k=$(basename "$b")
            KW_POLICY=$P KW_THREADS=$T /usr/bin/time -l "$b" c "$f" "$o.out" 2> "$o.err" >/dev/null
            i=$(awk '/instructions retired/{print $1}' "$o.err"); w=$(awk '/real/{print $1}' "$o.err")
            echo "$i $w" >> "$o.$k"
        done
        r=$((r+1))
    done
    for b in $bins; do
        k=$(basename "$b")
        sort -n "$o.$k" | awk -v f="$(basename "$f")" -v k="$k" -v l="$load" '{i[NR]=$1; w[NR]=$2} END {m=int((NR+1)/2); printf "%s\t%s\t%d\t%s\tload1 %s\n", f, k, i[m], w[m], l}'
    done
    rm -f "$o".*
done
