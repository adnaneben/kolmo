#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file. BF_CHECK over a list of inputs: for every input, policy and thread count,
# build/p4j/bf/p4j-bf-chk (BF_CHECK: aborts when the sort's counts differ from the column's) encodes, its frame must be
# byte-identical to REF's (the base binary), and it must decode to the input. Prints one line per case with the number
# of segments whose counts were checked, and "BFCHECK PASS cases checked-segments" at the end; exit 1 on any failure.
#   bfcheck.sh REF TMP LIST          LIST: one input path per line (or a panel .tsv: the path is its last column)
# Environment: POLICIES (default "8 9 10 11 12"), THREADS (default "1 4"), CHK (default build/p4j/bf/p4j-bf-chk; the
# sanitizer builds p4j-bf-cli-san / -cli-tsan of probes-bf/build.sh write the same lines).
set -eu
here=$(cd "$(dirname "$0")" && pwd -P)
CHK=${CHK:-$(cd "$here/../../../.." && pwd -P)/build/p4j/bf/p4j-bf-chk}
REF=$1; TMP=$2; LIST=$3
mkdir -p "$TMP"
cases=0; segs=0; autos=0
for path in $(awk -F'\t' '{print $NF}' "$LIST"); do
    for p in ${POLICIES:-8 9 10 11 12}; do
        for t in ${THREADS:-1 4}; do
            KW_POLICY=$p KW_THREADS=$t nice -n 10 "$REF" c "$path" "$TMP/ref.kw"
            if ! KW_POLICY=$p KW_THREADS=$t nice -n 10 "$CHK" c "$path" "$TMP/chk.kw" 2> "$TMP/chk.err"; then
                echo "BF_CHECK FAILED policy=$p threads=$t $path"; cat "$TMP/chk.err"; exit 1; fi
            if grep -v "^BF_CHECK: segment of .* counts equal\|^BF_CHECK: auto rule from counts agrees" "$TMP/chk.err"; then echo "unexpected stderr policy=$p threads=$t $path"; exit 1; fi
            cmp -s "$TMP/ref.kw" "$TMP/chk.kw" || { echo "DIFFERENT FRAME policy=$p threads=$t $path"; exit 1; }
            KW_THREADS=$t nice -n 10 "$CHK" d "$TMP/chk.kw" "$TMP/chk.out" 2>/dev/null
            cmp -s "$TMP/chk.out" "$path" || { echo "DECODE WRONG policy=$p threads=$t $path"; exit 1; }
            k=$(grep -c "counts equal" "$TMP/chk.err" || true)
            u=$(grep -c "auto rule" "$TMP/chk.err" || true)
            echo "same policy=$p threads=$t segments_checked=$k auto_checked=$u $(basename "$path")"
            cases=$((cases+1)); segs=$((segs+k)); autos=$((autos+u))
            rm -f "$TMP/ref.kw" "$TMP/chk.kw" "$TMP/chk.out" "$TMP/chk.err"
        done
    done
done
echo "BFCHECK PASS $cases cases, $segs segments checked, $autos auto decisions checked"
