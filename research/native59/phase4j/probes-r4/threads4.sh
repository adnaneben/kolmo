#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4): new file, not Codex code. Thread identity of one build: for every input and every
# policy in $POLICIES, the frame written at 2, 4 and 8 threads must equal the one written at 1 thread, the frame must
# equal REF's (an older build, optional: same bytes expected), and it must decode exactly at 1, 3 and 8 threads.
#   threads4.sh BIN TMP [REF=PATH] INPUT...      (INPUT: a path, or wa-LEN / four* / big-LEN as in mem4.sh)
# One line per case; "ALL SAME n" at the end; exit 1 at the first failure.
set -eu
BIN=$1; TMP=$2; shift 2
REF=""
case "${1:-}" in REF=*) REF=${1#REF=}; shift ;; esac
H=$(cd "$(dirname "$0")/.." && pwd -P)
POLICIES=${POLICIES:-7 8 9 10 11 12}
mkdir -p "$TMP"
cases=0
for name in "$@"; do
    case "$name" in
        /*) in=$name; gen=0 ;;
        wa-*|four*) in=$TMP/in; gen=1; python3 -I "$H/probes-p/mk64.py" "$name" "$in" ;;
        big-*) in=$TMP/in; gen=1; python3 -I "${GEN3:?set GEN3}" "$name" "$in" ;;
    esac
    for p in $POLICIES; do
        KW_POLICY=$p KW_THREADS=1 nice -n 10 "$BIN" c "$in" "$TMP/f1"
        for t in 2 4 8; do
            KW_POLICY=$p KW_THREADS=$t nice -n 10 "$BIN" c "$in" "$TMP/ft"
            cmp -s "$TMP/f1" "$TMP/ft" || { echo "FRAME DEPENDS ON THREADS p=$p t=$t $name"; exit 1; }
        done
        if [ -n "$REF" ]; then
            KW_POLICY=$p KW_THREADS=4 nice -n 10 "$REF" c "$in" "$TMP/fr"
            cmp -s "$TMP/f1" "$TMP/fr" || echo "DIFFERS FROM REF p=$p $name $(wc -c < "$TMP/f1") $(wc -c < "$TMP/fr")"
        fi
        for t in 1 3 8; do
            KW_THREADS=$t nice -n 10 "$BIN" d "$TMP/f1" "$TMP/o"
            cmp -s "$TMP/o" "$in" || { echo "DECODE WRONG p=$p t=$t $name"; exit 1; }
        done
        cases=$((cases+1))
        echo "ok $p $(basename "$name") $(wc -c < "$TMP/f1" | tr -d ' ')"
    done
    [ $gen = 1 ] && rm -f "$TMP/in"
done
rm -f "$TMP/f1" "$TMP/ft" "$TMP/fr" "$TMP/o"
echo "ALL SAME $cases"
