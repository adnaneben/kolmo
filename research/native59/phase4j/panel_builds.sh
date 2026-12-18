#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-17: new file, not Codex code (lane E). One pass over the panel that checks, for every file and
# every policy in $POLICIES (default "7 8 9 10 11 12": the P4J1 run coder and the five PJM policies):
#  - the frame of BIN at 4 threads is byte-identical to the one at 1 thread;
#  - BIN decodes it exactly at 1 and at 4 threads;
#  - each OTHER binary (scalar, x86-64 SSE2, x86-64 scalar; the x86-64 ones run under Rosetta on an arm64 Mac)
#    writes the byte-identical frame at 1 thread, and the first OTHER binary decodes it exactly.
# (panel_threads.sh and panel_cmp.sh do the same per binary pair; this one encodes each case once per binary.)
#   panel_builds.sh BIN TMP PANEL.tsv... [-- OTHER...]
# One line per case: "ok POLICY FAMILY KIND BYTES OUT_BYTES NAME"; "ALL SAME" at the end; exit 1 at the first failure.
set -eu
BIN=$1; TMP=$2; shift 2
panels=""
while [ $# -gt 0 ] && [ "$1" != "--" ]; do panels="$panels $1"; shift; done
[ $# -gt 0 ] && shift
POLICIES=${POLICIES:-7 8 9 10 11 12}
mkdir -p "$TMP"
cases=0
for panel in $panels; do
    while IFS='	' read -r fam kind bytes path; do
        [ -n "$path" ] || continue
        for p in $POLICIES; do
            KW_POLICY=$p KW_THREADS=1 nice -n 10 "$BIN" c "$path" "$TMP/f1.kw"
            KW_POLICY=$p KW_THREADS=4 nice -n 10 "$BIN" c "$path" "$TMP/f4.kw"
            cmp -s "$TMP/f1.kw" "$TMP/f4.kw" || { echo "FRAME DEPENDS ON THREADS policy=$p $path"; exit 1; }
            for t in 1 4; do
                KW_THREADS=$t nice -n 10 "$BIN" d "$TMP/f1.kw" "$TMP/out"
                cmp -s "$TMP/out" "$path" || { echo "DECODE WRONG policy=$p threads=$t $path"; exit 1; }
            done
            first=1
            for o in "$@"; do
                KW_POLICY=$p KW_THREADS=1 nice -n 10 "$o" c "$path" "$TMP/fo.kw"
                cmp -s "$TMP/f1.kw" "$TMP/fo.kw" || { echo "DIFFERENT FRAME policy=$p $o $path"; exit 1; }
                if [ $first = 1 ]; then
                    KW_THREADS=1 nice -n 10 "$o" d "$TMP/f1.kw" "$TMP/out"
                    cmp -s "$TMP/out" "$path" || { echo "DECODE WRONG policy=$p $o $path"; exit 1; }
                    first=0
                fi
            done
            echo "ok $p $fam $kind $bytes $(wc -c < "$TMP/f1.kw" | tr -d ' ') $(basename "$path")"
            rm -f "$TMP/f1.kw" "$TMP/f4.kw" "$TMP/fo.kw" "$TMP/out"
            cases=$((cases+1))
        done
    done < "$panel"
done
echo "ALL SAME: $cases cases (frames identical at threads 1 and 4 and in $# other builds, decoded exactly)"
