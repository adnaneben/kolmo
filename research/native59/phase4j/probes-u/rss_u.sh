#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane U): new file, measurement only. Decoder peaks per file: for every panel file, policy and
# binary, the frame is written once by the first binary (frames are identical across the binaries compared), then
# decoded by each binary REPS times at THREADS; prints the maximum of the runs of ru_maxrss ("maximum resident set
# size", the official column) and of the peak memory footprint, both in MiB, from /usr/bin/time -l.
#   rss_u.sh PANEL.tsv OUT.tsv TMP BIN...     (POLICIES default "8 9 10", THREADS default "1", REPS default 3)
#   A binary given as c18 is bench/bin/c18 (its own frame).
set -eu
PANEL=$1; OUT=$2; TMP=$3; shift 3
POL=${POLICIES:-8 9 10}; TH=${THREADS:-1}; REPS=${REPS:-3}
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
mkdir -p "$TMP"
[ -s "$OUT" ] || printf 'file\tbytes\tbin\tpolicy\tthreads\tmaxrss_MiB\tfootprint_MiB\n' > "$OUT"
meas() { # BIN FRAME POLICY -> "rss fp" (max over REPS)
    r=0; f=0
    for k in $(seq "$REPS"); do
        KW_POLICY=$3 KW_THREADS=$TH /usr/bin/time -l nice -n 10 "$1" d "$2" "$TMP/o" 2> "$TMP/t" >/dev/null
        rr=$(awk '/maximum resident set size/{print $1}' "$TMP/t"); ff=$(awk '/peak memory footprint/{print $1}' "$TMP/t")
        [ "$rr" -gt "$r" ] && r=$rr; [ "$ff" -gt "$f" ] && f=$ff
    done
    echo "$r $f"
}
while IFS='	' read -r fam kind bytes path; do
    [ -n "$path" ] || continue
    name=$(basename "$path")
    for p in $POL; do
        first=""
        for b in "$@"; do
            bin=$b; [ "$b" = c18 ] && bin=$B/c18
            if [ "$b" = c18 ]; then
                [ "$p" = "$(echo $POL | awk '{print $1}')" ] || continue
                "$bin" c "$path" "$TMP/c18.kw"; fr=$TMP/c18.kw
            else
                if [ -z "$first" ]; then KW_POLICY=$p KW_THREADS=1 "$bin" c "$path" "$TMP/f.kw"; first=1; fi
                fr=$TMP/f.kw
            fi
            m=$(meas "$bin" "$fr" "$p"); rss=${m% *}; fp=${m#* }
            cmp -s "$TMP/o" "$path" || { echo "WRONG DECODE $b $p $name"; exit 1; }
            printf '%s\t%s\t%s\t%s\t%s\t%.2f\t%.2f\n' "$name" "$bytes" "$(basename "$b")" "$p" "$TH" \
                "$(echo "$rss/1048576" | bc -l)" "$(echo "$fp/1048576" | bc -l)" >> "$OUT"
        done
    done
done < "$PANEL"
rm -f "$TMP/o" "$TMP/t" "$TMP/f.kw" "$TMP/c18.kw"
