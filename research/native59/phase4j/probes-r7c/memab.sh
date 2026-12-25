#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Encoder (or decoder) peaks of several binaries on one input,
# alternated (ABC.., then reversed, ROUNDS times), /usr/bin/time -l: ru_maxrss and peak footprint in bytes per run.
#   SIDE=c|d POL=8 THR=4 ROUNDS=3 sh probes-r7c/memab.sh INPUT BIN...      (BIN: a path; decodes check the output)
set -u
IN=$1; shift
S=${TMPDIR:-/tmp}/r7c-memab.$$; mkdir -p "$S"
SIDE=${SIDE:-c}; POL=${POL:-8}; THR=${THR:-4}; ROUNDS=${ROUNDS:-3}
one() {
    if [ "$SIDE" = c ]; then
        KW_POLICY=$POL KW_THREADS=$THR /usr/bin/time -l "$1" c "$IN" "$S/z" 2> "$S/t" || echo "FAIL $1"
    else
        [ -f "$S/z.$POL" ] || KW_POLICY=$POL KW_THREADS=4 "$1" c "$IN" "$S/z.$POL"
        KW_THREADS=$THR /usr/bin/time -l "$1" d "$S/z.$POL" "$S/o" 2> "$S/t" || echo "FAIL $1"
        cmp -s "$IN" "$S/o" || echo "WRONG $1"
    fi
    rss=$(awk '/maximum resident/ {print $1}' "$S/t"); f=$(awk '/peak memory footprint/ {print $1}' "$S/t")
    echo "$(basename "$1") $SIDE p$POL T$THR $rss $f"
}
k=0
while [ $k -lt "$ROUNDS" ]; do
    for b in "$@"; do one "$b"; done
    rev=""; for b in "$@"; do rev="$b $rev"; done
    for b in $rev; do one "$b"; done
    k=$((k+1))
done
echo "load $(uptime | sed 's/.*averages*: //')"
rm -rf "$S"
