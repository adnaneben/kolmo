#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane M): new file, not Codex code. Lane M changes only the decoder (inverse.c and the frame
# patch probes-m/frame-m.patch), so: for every file, every policy in $POLICIES (default 7..12):
#   REF c at 4 threads, NEW c at $ETHREADS (default "1 4"): the frames must be byte-identical;
#   NEW d at every thread count in $DTHREADS (default "1 2 4 8"): the output must equal the input.
#   panel_m.sh REF NEW TMP FILE|PANEL.tsv...
# One line per case, "ALL SAME: N cases" at the end, exit 1 at the first difference.
set -eu
REF=$1; NEW=$2; TMP=$3; shift 3
POLICIES=${POLICIES:-7 8 9 10 11 12}
ETHREADS=${ETHREADS:-1 4}
DTHREADS=${DTHREADS:-1 2 4 8}
mkdir -p "$TMP"
cases=0
one() { # path
    path=$1
    for p in $POLICIES; do
        KW_POLICY=$p KW_THREADS=4 nice -n 10 "$REF" c "$path" "$TMP/ref.kw"
        for t in $ETHREADS; do
            KW_POLICY=$p KW_THREADS=$t nice -n 10 "$NEW" c "$path" "$TMP/new.kw"
            cmp -s "$TMP/ref.kw" "$TMP/new.kw" || { echo "DIFFERENT FRAME policy=$p ethreads=$t $path"; exit 1; }
        done
        for t in $DTHREADS; do
            KW_THREADS=$t nice -n 10 "$NEW" d "$TMP/ref.kw" "$TMP/new.out"
            cmp -s "$TMP/new.out" "$path" || { echo "NEW DECODE WRONG policy=$p dthreads=$t $path"; exit 1; }
            cases=$((cases+1))
        done
        echo "same policy=$p $(wc -c < "$TMP/ref.kw" | tr -d ' ') $(basename "$path") enc[$ETHREADS] dec[$DTHREADS]"
        rm -f "$TMP/ref.kw" "$TMP/new.kw" "$TMP/new.out"
    done
}
for a in "$@"; do
    case "$a" in
        *.tsv) while IFS='	' read -r fam kind bytes path; do [ -n "$path" ] && one "$path"; done < "$a" ;;
        *) one "$a" ;;
    esac
done
echo "ALL SAME: $cases cases (frames identical to REF, NEW decodes exact)"
