#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane T): new file, not Codex code. Builds and runs the encoder memory ledger (ledger.h,
# ledger.c; ROUND5.md lane T step 0a). Measurement only.
#   sh probes-t/ledger.sh build                 -> $TMP/ledger (the command line of bench/bin/p4j-sf + the ledger)
#   sh probes-t/ledger.sh run OUT.log INPUT...  -> for each input, KW_POLICY in $POLICIES (default 8), KW_THREADS in
#                                                  $THREADS (default 1 4), SPLIT in $SPLITS (default "0"; 1 = the
#                                                  scratch rule below cuts a 32-64 MiB input into two equal blocks)
# The binary is compiled from a scratch COPY of frame.c into which one line is patched at the top of j_enc_split():
#     if(getenv("LEDGER_SPLIT2") && count==1 && n>J_BIG) return 2;
# so that "webster split in two" can be measured before step 1 exists. Without LEDGER_SPLIT2 the copy is frame.c.
# FRAME=path selects another frame.c (e.g. the base's, from git show claude/p4j-sf:...); default this tree's.
# INPUT: a path, or four16 (probes-p/mk64.py, written to $TMP and deleted afterwards).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$here/../../.." && pwd -P)
WRAP=${WRAP:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers}
TMP=${TMP:-/private/tmp/claude-501/s/022577916842/scratchpad/t/ledger}
mkdir -p "$TMP"
cmd=$1; shift
if [ "$cmd" = build ]; then
    sed 's/^\(    unsigned count=j_enc_count(n);\)$/\1 if(getenv("LEDGER_SPLIT2") \&\& count==1 \&\& n>J_BIG) return 2;/' \
        "${FRAME:-$here/frame.c}" > "$TMP/frame_ledger.c"
    grep -q 'LEDGER_SPLIT2' "$TMP/frame_ledger.c" || { echo "patch failed"; exit 1; }
    cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX \
        -include "$here/probes-t/ledger.h" -I"$WRAP" -I"$here" -I"$root/src" \
        "$here/cli.c" "$TMP/frame_ledger.c" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" \
        "$root/src/algo/krans.c" "$root/src/algo/par.c" "$here/probes-t/ledger.c" -lpthread -o "$TMP/${LEDGER_BIN:-ledger}"
    echo "built $TMP/${LEDGER_BIN:-ledger}"
    exit 0
fi
OUT=$1; shift
for name in "$@"; do
    case "$name" in
        four16) in=$TMP/four16; python3 -I "$here/probes-p/mk64.py" four16 "$in"; gen=1 ;;
        *) in=$name; gen=0 ;;
    esac
    for p in ${POLICIES:-8}; do for t in ${THREADS:-1 4}; do for s in ${SPLITS:-0}; do
        if [ "$s" = 1 ]; then sp=LEDGER_SPLIT2=1; else sp=LEDGER_NOSPLIT=1; fi
        echo "== $(basename "$name") policy $p threads $t split $s n $(wc -c < "$in" | tr -d ' ')" >> "$OUT"
        env $sp KW_POLICY=$p KW_THREADS=$t LEDGER_TRACE=${LEDGER_TRACE:-1} /usr/bin/time -l nice -n 10 "$TMP/${LEDGER_BIN:-ledger}" c "$in" "$TMP/f" 2>> "$OUT"
        "${DEC:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/p4j-sf}" d "$TMP/f" "$TMP/o" 2>/dev/null || true
        cmp -s "$TMP/o" "$in" && echo "roundtrip ok $(wc -c < "$TMP/f" | tr -d ' ')" >> "$OUT" || echo "roundtrip FAIL" >> "$OUT"
    done; done; done
    [ $gen = 1 ] && rm -f "$in"
    rm -f "$TMP/f" "$TMP/o"
done
echo "LEDGER RUN DONE" >> "$OUT"
