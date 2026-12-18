#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane M): new file, a probe. Decoder peak footprint and wall time (/usr/bin/time -l), one and
# four threads, OLD and NEW decoding the same frames (written once by OLD; the encoder is the same), plus codec 18
# (C18 c/d). Each decode runs REPS times (default 3), OLD and NEW alternated; the median wall and the largest peak
# are printed. Wall times are development hints from a shared machine, not timing evidence.
#   memwall.sh OLD NEW C18 TMP FILE...      (POLICIES default "7 9")
set -u
OLD=$1; NEW=$2; C18=$3; TMP=$4; shift 4
POLICIES=${POLICIES:-7 9}
REPS=${REPS:-3}
mkdir -p "$TMP"
one() { # BIN THREADS FRAME -> "wall peakMiB ok|BAD"
    /usr/bin/time -l env KW_THREADS=$2 "$1" d "$3" "$TMP/o" 2> "$TMP/t" >/dev/null
    awk '/real/{r=$1}/peak memory footprint/{p=$1/1048576}END{printf "%.3f %.1f", r, p}' "$TMP/t"
    cmp -s "$TMP/o" "$IN" && echo " ok" || echo " BAD"
}
med() { sort -n | awk '{a[NR]=$1}END{print a[int((NR+1)/2)]}'; }
echo "input	bytes	codec	threads	frame_bytes	dec_wall_med_s	dec_peak_MiB	roundtrip"
for IN in "$@"; do
    nb=$(wc -c < "$IN" | tr -d ' ')
    "$C18" c "$IN" "$TMP/c18.kw" >/dev/null
    for t in 1 4; do
        rm -f "$TMP/w"; pk=0; rt=ok
        for r in $(seq "$REPS"); do set -- $(one "$C18" $t "$TMP/c18.kw"); echo "$1" >> "$TMP/w"; pk=$(echo "$2 $pk" | awk '{print ($1>$2)?$1:$2}'); [ "$3" = ok ] || rt=BAD; done
        echo "$(basename "$IN")	$nb	c18	$t	$(wc -c < "$TMP/c18.kw" | tr -d ' ')	$(med < "$TMP/w")	$pk	$rt"
    done
    for p in $POLICIES; do
        KW_POLICY=$p KW_THREADS=4 "$OLD" c "$IN" "$TMP/f.kw" >/dev/null
        fb=$(wc -c < "$TMP/f.kw" | tr -d ' ')
        for t in 1 4; do
            rm -f "$TMP/wo" "$TMP/wn"; po=0; pn=0; ro=ok; rn=ok
            for r in $(seq "$REPS"); do
                set -- $(one "$OLD" $t "$TMP/f.kw"); echo "$1" >> "$TMP/wo"; po=$(echo "$2 $po" | awk '{print ($1>$2)?$1:$2}'); [ "$3" = ok ] || ro=BAD
                set -- $(one "$NEW" $t "$TMP/f.kw"); echo "$1" >> "$TMP/wn"; pn=$(echo "$2 $pn" | awk '{print ($1>$2)?$1:$2}'); [ "$3" = ok ] || rn=BAD
            done
            echo "$(basename "$IN")	$nb	old-p$p	$t	$fb	$(med < "$TMP/wo")	$po	$ro"
            echo "$(basename "$IN")	$nb	new-p$p	$t	$fb	$(med < "$TMP/wn")	$pn	$rn"
        done
    done
    rm -f "$TMP/o" "$TMP/f.kw" "$TMP/c18.kw" "$TMP/t"
done
echo "MEMWALL DONE"
