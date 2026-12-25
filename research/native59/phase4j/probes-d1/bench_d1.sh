#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): one bench session of lane D1 (lane P0's bench_p0.sh with D1's arms): bench.py
# BENCH_REPS=3, the 30 panel files, arms alternated file by file by probes-v/bench_alt.sh (order reversed on every other
# file). For each preset of PRESETS (default lite mix fast): the base p4j-r6p0, p4j-d1 and the A/A arm (p4j-r6p0 under
# a second name); plus p4j-rf-fast and c18 as references. ORDER=rev puts p4j-d1 first in each triple. THREADS sets
# KW_THREADS (default 1). Waits for the quiet window's last line to be an end; records load at start and end.
#   sh bench_d1.sh ROWS LOG [fwd|rev]
H=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
ROWS=$1; LOG=$2; ORD=${3:-fwd}
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window" >> "$LOG"; sleep 180; done
arms=""
for p in ${PRESETS:-lite mix fast}; do
  if [ "$ORD" = rev ]; then arms="$arms p4j-d1-$p p4j-r6p0-$p p4j-r6p0-$p-aa-d1"; else arms="$arms p4j-r6p0-$p p4j-d1-$p p4j-r6p0-$p-aa-d1"; fi
done
arms="$arms ${REFS-p4j-rf-fast c18}"
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') order $ORD threads ${THREADS:-1}" >> "$LOG"
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=${THREADS:-1} bash "$H/probes-v/bench_alt.sh" "$B" "$ROWS" \
    /private/tmp/claude-501/s/022577916842/scratchpad/d1/bench-$ORD $arms 2>> "$LOG"
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
echo "BENCH DONE" >> "$LOG"
