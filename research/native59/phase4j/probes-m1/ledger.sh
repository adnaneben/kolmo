#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code (adapted from lane T's probes-t/ledger.sh). The encoder memory
# ledger of plan/ROUND6.md lane M1 (steps 0b and 4). Measurement only; no codec file is changed.
#   sh probes-m1/ledger.sh build                -> $TMP/$LEDGER_BIN (default "ledger"): the bench command line (cli.c,
#                                                 the flags of bench/bin/p4j-rf) of THIS tree, with ledger.h forced in.
#                                                 SORTPROBE=1 compiles a probe COPY of sort.c with two log lines
#                                                 inserted (M1_LEVEL after the naming, M1_TRYLS after try_ls(); printed
#                                                 when M1_LEVELS is set). SRC=dir takes the codec files from dir.
#   sh probes-m1/ledger.sh run OUT.log INPUT...  -> for each input, KW_POLICY in $POLICIES (default 8) and KW_THREADS in
#                                                 $THREADS (default "1 4"): the ledger, /usr/bin/time -l, and a round
#                                                 trip with $DEC (default bench/bin/p4j-rf).
set -eu
here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$here/../../.." && pwd -P)
src=${SRC:-$here}
WRAP=${WRAP:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers}
TMP=${TMP:-/private/tmp/claude-501/s/022577916842/scratchpad/m1/ledger}
BIN=${LEDGER_BIN:-ledger}
mkdir -p "$TMP"
cmd=$1; shift
if [ "$cmd" = build ]; then
    sortc=$src/sort.c
    if [ "${SORTPROBE:-0}" = 1 ]; then
        sed -e 's/^\(        PROBE(P_NAMING);\)$/\1 M1_LEVEL(s,n,m,classes,wide);/' \
            -e 's/^\(            int rc=try_ls(ids,m,classes,order,n,s\.spare,s\.nspare);\)\(.*\)$/\1 M1_TRYLS(rc,m,classes);\2/' \
            "$src/sort.c" > "$TMP/sort_probe_m1.c"
        grep -q 'M1_LEVEL(s' "$TMP/sort_probe_m1.c" || { echo "patch 1 failed"; exit 1; }
        grep -q 'M1_TRYLS(rc' "$TMP/sort_probe_m1.c" || { echo "patch 2 failed"; exit 1; }
        sortc=$TMP/sort_probe_m1.c
    fi
    cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX \
        -include "$here/probes-m1/ledger.h" -I"$WRAP" -I"$src" -I"$root/src" \
        "$src/cli.c" "$src/frame.c" "$sortc" "$src/inverse.c" "$src/model/pjm.c" \
        "$root/src/algo/krans.c" "$root/src/algo/par.c" "$here/probes-m1/ledger.c" -lpthread -o "$TMP/$BIN"
    echo "built $TMP/$BIN"
    exit 0
fi
OUT=$1; shift
for in in "$@"; do
    for p in ${POLICIES:-8}; do for t in ${THREADS:-1 4}; do
        echo "== $(basename "$in") policy $p threads $t n $(wc -c < "$in" | tr -d ' ')" >> "$OUT"
        env KW_POLICY=$p KW_THREADS=$t LEDGER_TRACE=${LEDGER_TRACE:-0} /usr/bin/time -l nice -n 10 "$TMP/$BIN" c "$in" "$TMP/f" 2>> "$OUT"
        "${DEC:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/p4j-rf}" d "$TMP/f" "$TMP/o" 2>/dev/null || true
        cmp -s "$TMP/o" "$in" && echo "roundtrip ok $(wc -c < "$TMP/f" | tr -d ' ')" >> "$OUT" || echo "roundtrip FAIL" >> "$OUT"
    done; done
    rm -f "$TMP/f" "$TMP/o"
done
echo "LEDGER RUN DONE" >> "$OUT"
