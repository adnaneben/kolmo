#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Lane P0's bench_p0.sh (lanes/P0-files/) for lane E1: bench.py
# BENCH_REPS=3, KW_THREADS=$THREADS (default 1), the 30 panel files, for every preset the base p4j-r6p0, lane E1's
# p4j-e1 and an A/A arm (p4j-r6p0 again, codecs.d/p4j-e1.json), alternated file by file by probes-v/bench_alt.sh (order
# reversed on every other file). ORDER=rev puts p4j-e1 first in each triple. Waits for the quiet-window log.
#   sh bench_e1.sh ROWS LOG [rev]
H=$(cd "$(dirname "$0")/.." && pwd -P)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
ROWS=$1; LOG=$2; ORD=${3:-fwd}
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window" >> "$LOG"; sleep 180; done
arms=""
for p in ${PRESETS:-runs lite mix fast strong auto}; do
  if [ "$ORD" = rev ]; then arms="$arms p4j-e1-$p p4j-r6p0-$p p4j-r6p0-$p-aa-e1"; else arms="$arms p4j-r6p0-$p p4j-e1-$p p4j-r6p0-$p-aa-e1"; fi
done
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') order $ORD threads ${THREADS:-1}" >> "$LOG"
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=${THREADS:-1} bash "$H/probes-v/bench_alt.sh" "$B" "$ROWS" \
    /private/tmp/claude-501/s/022577916842/scratchpad/e1/bench-$ORD $arms 2>> "$LOG"
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
echo "BENCH DONE" >> "$LOG"
