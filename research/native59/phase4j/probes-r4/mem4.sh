#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4): new file, not Codex code. Peak memory footprint (/usr/bin/time -l) of encode and
# decode, at 1 and 4 threads, for each P4J build in $BINS (policies $POLICIES) and codec 18 (bench/bin/c18), with
# a round-trip check. Adapted from the round-3 verifier's verify-r3/mem3.sh (claude/p4j-r3-verify).
#   BINS="NAME=PATH ..." POLICIES="7 8 9 10" mem4.sh OUT.tsv INPUT...
# INPUT: a path, or a generated name: wa-LEN / four16 (probes-p/mk64.py), big-LEN (the verifier's gen3.py, path
# in $GEN3); generated inputs are written to $TMP and deleted afterwards.
set -u
OUT=$1; shift
H=$(cd "$(dirname "$0")/.." && pwd -P)
C18=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/c18
TMP=${TMP:-/private/tmp/claude-501/s/022577916842/scratchpad/r4/mem}
POLICIES=${POLICIES:-7 8 9 10}
THREADS=${THREADS:-1 4}
mkdir -p "$TMP"
peak() { /usr/bin/time -l nice -n 10 "$@" 2>&1 >/dev/null | awk '/peak memory footprint/{printf "%.1f", $1/1048576}'; }
[ -f "$OUT" ] || printf 'input\tbuild\tpolicy\tthreads\tout\tenc_peak_MiB\tdec_peak_MiB\troundtrip\n' > "$OUT"
for name in "$@"; do
    case "$name" in
        /*) in=$name; gen=0 ;;
        wa-*|four*) in=$TMP/in; gen=1; python3 -I "$H/probes-p/mk64.py" "$name" "$in" ;;
        big-*) in=$TMP/in; gen=1; python3 -I "${GEN3:?set GEN3}" "$name" "$in" ;;
        *) echo "unknown input $name"; exit 1 ;;
    esac
    for t in $THREADS; do
        e=$(KW_THREADS=$t peak "$C18" c "$in" "$TMP/f"); d=$(KW_THREADS=$t peak "$C18" d "$TMP/f" "$TMP/o")
        rt=ok; cmp -s "$TMP/o" "$in" || rt=FAIL
        printf '%s\tc18\t-\t%s\t%s\t%s\t%s\t%s\n' "$(basename "$name")" $t "$(wc -c < "$TMP/f" | tr -d ' ')" "$e" "$d" $rt >> "$OUT"
        for p in $POLICIES; do
            for nb in $BINS; do
                n=${nb%%=*}; b=${nb#*=}
                e=$(KW_POLICY=$p KW_THREADS=$t peak "$b" c "$in" "$TMP/f"); d=$(KW_THREADS=$t peak "$b" d "$TMP/f" "$TMP/o")
                rt=ok; cmp -s "$TMP/o" "$in" || rt=FAIL
                printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$(basename "$name")" "$n" $p $t "$(wc -c < "$TMP/f" | tr -d ' ')" "$e" "$d" $rt >> "$OUT"
            done
        done
    done
    [ $gen = 1 ] && rm -f "$TMP/in"
    rm -f "$TMP/f" "$TMP/o"
done
echo "MEM DONE"
