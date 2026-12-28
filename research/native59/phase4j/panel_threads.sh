#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-17: new file, not Codex code (lane C). Round trip of every panel file with one binary at several
# thread counts: the frame written at each count in $THREADS (default "1 4") must be byte-identical to the one
# written at the first, and every frame must decode exactly at every count (so the P4J1 decoder's nested threads
# and its interleaved chains are exercised at 1 thread and at several).
#   panel_threads.sh BIN TMP PANEL.tsv...      (environment: THREADS; KW_POLICY passes through)
# One line per file: "ok FAMILY KIND BYTES OUT_BYTES NAME"; "ALL SAME" at the end; exit 1 at the first failure.
set -eu
BIN=$1; TMP=$2; shift 2
THREADS=${THREADS:-1 4}
mkdir -p "$TMP"
files=0
for panel in "$@"; do
    while IFS='	' read -r fam kind bytes path; do
        [ -n "$path" ] || continue
        first=""
        for t in $THREADS; do
            KW_THREADS=$t nice -n 10 "$BIN" c "$path" "$TMP/f.$t.kw"
            if [ -z "$first" ]; then first=$t
            elif ! cmp -s "$TMP/f.$first.kw" "$TMP/f.$t.kw"; then echo "FRAME DEPENDS ON THREADS ($first vs $t): $path"; exit 1; fi
        done
        for t in $THREADS; do
            KW_THREADS=$t nice -n 10 "$BIN" d "$TMP/f.$first.kw" "$TMP/out"
            cmp -s "$TMP/out" "$path" || { echo "DECODE WRONG threads=$t $path"; exit 1; }
        done
        echo "ok $fam $kind $bytes $(wc -c < "$TMP/f.$first.kw" | tr -d ' ') $(basename "$path")"
        rm -f "$TMP"/f.*.kw "$TMP/out"
        files=$((files+1))
    done < "$panel"
done
echo "ALL SAME: $files files (frames identical at threads $THREADS, each decoded exactly at each)"
