#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane U): new file, test only. Exact decodes at many thread counts: for every panel file and
# policy, BIN encodes at one thread, then decodes the frame at every count in DTHREADS (default "1 2 3 4 8 16"); each
# output must equal the input (cmp). One line per file and policy, "ALL EXACT" and the case count at the end.
#   threads_u.sh BIN TMP PANEL.tsv...      (POLICIES default "7 8 9 10 11 12")
set -eu
BIN=$1; TMP=$2; shift 2
mkdir -p "$TMP"
n=0
for panel in "$@"; do
    while IFS='	' read -r fam kind bytes path; do
        [ -n "$path" ] || continue
        for p in ${POLICIES:-7 8 9 10 11 12}; do
            KW_POLICY=$p KW_THREADS=1 nice -n 10 "$BIN" c "$path" "$TMP/f.kw"
            for t in ${DTHREADS:-1 2 3 4 8 16}; do
                KW_THREADS=$t nice -n 10 "$BIN" d "$TMP/f.kw" "$TMP/o"
                cmp -s "$TMP/o" "$path" || { echo "WRONG policy=$p threads=$t $path"; exit 1; }
                n=$((n+1))
            done
            echo "exact policy=$p threads=${DTHREADS:-1 2 3 4 8 16} $(basename "$path")"
        done
    done < "$panel"
done
rm -f "$TMP/f.kw" "$TMP/o"
echo "ALL EXACT: $n decodes"
