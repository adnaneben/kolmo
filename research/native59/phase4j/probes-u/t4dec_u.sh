#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane U): new file, measurement only, NOT OFFICIAL TIMING. Decode wall time and peak footprint at
# THREADS (default 4) of OLD and NEW on the same frame (written once by OLD at that thread count; the frames are
# identical, panel_cmp), REPS (default 5) alternations OLD, NEW; prints per file and policy the median wall seconds,
# the NEW/OLD ratio and the largest peak footprint (MiB) of each. For lane U's two-pass schedule with the release
# (frame.c b4_unpack_ex()): on frames of 2+ blocks at 2+ threads it no longer overlaps one block's inverse with
# another block's column decode.
#   t4dec_u.sh OLD NEW TMP FILE...      (POLICIES default "8 9 10")
set -eu
OLD=$1; NEW=$2; TMP=$3; shift 3
TH=${THREADS:-4}; REPS=${REPS:-5}
mkdir -p "$TMP"
one() { # BIN FRAME -> "wall fp"
    KW_THREADS=$TH /usr/bin/time -l nice -n 10 "$1" d "$2" "$TMP/o" 2> "$TMP/t" >/dev/null
    printf '%s %s\n' "$(awk '/ real /{print $1}' "$TMP/t")" "$(awk '/peak memory footprint/{print $1}' "$TMP/t")"
}
med() { sort -n | awk '{a[NR]=$1} END{print a[int((NR+1)/2)]}'; }
for f in "$@"; do
    for p in ${POLICIES:-8 9 10}; do
        KW_POLICY=$p KW_THREADS=$TH "$OLD" c "$f" "$TMP/f.kw"
        : > "$TMP/old"; : > "$TMP/new"
        for k in $(seq "$REPS"); do
            one "$OLD" "$TMP/f.kw" >> "$TMP/old"; cmp -s "$TMP/o" "$f" || { echo "OLD WRONG $f $p"; exit 1; }
            one "$NEW" "$TMP/f.kw" >> "$TMP/new"; cmp -s "$TMP/o" "$f" || { echo "NEW WRONG $f $p"; exit 1; }
        done
        wo=$(cut -d' ' -f1 "$TMP/old" | med); wn=$(cut -d' ' -f1 "$TMP/new" | med)
        mo=$(cut -d' ' -f2 "$TMP/old" | sort -n | tail -1); mn=$(cut -d' ' -f2 "$TMP/new" | sort -n | tail -1)
        printf '%s\tp%s\tT%s\twall %s -> %s (x%.3f)\tpeak %.2f -> %.2f MiB\n' "$(basename "$f")" "$p" "$TH" "$wo" "$wn" \
            "$(echo "$wn/$wo" | bc -l)" "$(echo "$mo/1048576" | bc -l)" "$(echo "$mn/1048576" | bc -l)"
    done
done
rm -f "$TMP/o" "$TMP/t" "$TMP/f.kw" "$TMP/old" "$TMP/new"
