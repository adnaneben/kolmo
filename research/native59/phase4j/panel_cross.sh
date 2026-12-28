#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-17: new file, not Codex code (lane B). The trial policy writes ordinary P4B1 frames; this proves
# it on the panel: every frame NEW writes is decoded exactly by Codex's original decoder (REF, e.g. bench/bin/p4b1)
# and by NEW itself, and the frame bytes are the same for every thread count in $THREADS.
#   panel_cross.sh REF NEW TMP PANEL.tsv...       (environment: THREADS, default "1 4"; KW_POLICY passes through)
# One line per file to stdout: "ok FAMILY KIND BYTES OUT_BYTES NAME"; "ALL DECODED" at the end; exit 1 at the first
# failure. REF and NEW are kwrap.h command lines (`c|d IN OUT`).
set -eu
REF=$1; NEW=$2; TMP=$3; shift 3
THREADS=${THREADS:-1 4}
mkdir -p "$TMP"
files=0
for panel in "$@"; do
    while IFS='	' read -r fam kind bytes path; do
        [ -n "$path" ] || continue
        first=""
        for t in $THREADS; do
            KW_THREADS=$t nice -n 10 "$NEW" c "$path" "$TMP/new.$t.kw"
            if [ -z "$first" ]; then first=$t
            elif ! cmp -s "$TMP/new.$first.kw" "$TMP/new.$t.kw"; then echo "THREADS CHANGE BYTES $t $path"; exit 1; fi
        done
        nice -n 10 "$REF" d "$TMP/new.$first.kw" "$TMP/ref.out"
        nice -n 10 "$NEW" d "$TMP/new.$first.kw" "$TMP/new.out"
        cmp -s "$TMP/ref.out" "$path" || { echo "REF DECODE WRONG $path"; exit 1; }
        cmp -s "$TMP/new.out" "$path" || { echo "NEW DECODE WRONG $path"; exit 1; }
        echo "ok $fam $kind $bytes $(wc -c < "$TMP/new.$first.kw" | tr -d ' ') $(basename "$path")"
        rm -f "$TMP"/new.*.kw "$TMP/ref.out" "$TMP/new.out"
        files=$((files+1))
    done < "$panel"
done
echo "ALL DECODED: $files files (REF and NEW decode NEW's frames exactly; frames equal for threads $THREADS)"
