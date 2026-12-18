#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-17: new file, not Codex code. Whole-frame identity of phase4j against Codex's P4B1 on the
# development panel (lane A, "same bytes, faster").
#   panel_cmp.sh REF NEW TMP PANEL.tsv... [-- POLICIES -- THREADS]
# For every panel file, every policy in $POLICIES (default "0 1 4") and every thread count in $THREADS
# (default "1 4"): REF c and NEW c must write byte-identical files (cmp); then the frame is decoded by both
# binaries and each result must equal the input (cmp). One line per case to stdout, "ALL SAME" at the end,
# exit 1 at the first difference. REF and NEW are kwrap.h command lines (bench/wrappers/p4b1.c).
# Environment: POLICIES, THREADS. Temporary files live in TMP and are removed per case.
set -eu
REF=$1; NEW=$2; TMP=$3; shift 3
POLICIES=${POLICIES:-0 1 4}
THREADS=${THREADS:-1 4}
mkdir -p "$TMP"
cases=0
for panel in "$@"; do
    while IFS='	' read -r fam kind bytes path; do
        [ -n "$path" ] || continue
        for p in $POLICIES; do
            for t in $THREADS; do
                KW_POLICY=$p KW_THREADS=$t nice -n 10 "$REF" c "$path" "$TMP/ref.kw"
                KW_POLICY=$p KW_THREADS=$t nice -n 10 "$NEW" c "$path" "$TMP/new.kw"
                if ! cmp -s "$TMP/ref.kw" "$TMP/new.kw"; then echo "DIFFERENT FRAME $fam $kind policy=$p threads=$t $path"; exit 1; fi
                KW_THREADS=$t nice -n 10 "$REF" d "$TMP/new.kw" "$TMP/ref.out"
                KW_THREADS=$t nice -n 10 "$NEW" d "$TMP/new.kw" "$TMP/new.out"
                cmp -s "$TMP/ref.out" "$path" || { echo "REF DECODE WRONG policy=$p threads=$t $path"; exit 1; }
                cmp -s "$TMP/new.out" "$path" || { echo "NEW DECODE WRONG policy=$p threads=$t $path"; exit 1; }
                echo "same $fam $kind policy=$p threads=$t $(wc -c < "$TMP/new.kw" | tr -d ' ') $(basename "$path")"
                rm -f "$TMP/ref.kw" "$TMP/new.kw" "$TMP/ref.out" "$TMP/new.out"
                cases=$((cases+1))
            done
        done
    done < "$panel"
done
echo "ALL SAME: $cases cases (frames identical, both decoders exact)"
