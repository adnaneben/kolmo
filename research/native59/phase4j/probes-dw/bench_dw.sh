#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): one bench session of lane DW (lane D1's probes-d1/bench_d1.sh with DW's arms):
# bench.py BENCH_REPS=3, the 30 panel files, arms alternated file by file by probes-v/bench_alt.sh (order reversed on
# every other file). For each preset of PRESETS (default runs lite mix fast strong auto): the base p4j-r6fix, p4j-dw
# (NEW, default p4j-dw) and the base's A/A arm p4j-r6fix-aa; plus c18 (REFS). ORDER=rev puts NEW first in each
# triple. Waits for the quiet window's last line to be an end; records the load at start and end. The caller holds
# the final-session lock (bench/locks/final-session.lock) for a final session.
#   sh bench_dw.sh ROWS LOG [fwd|rev]
H=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
ROWS=$1; LOG=$2; ORD=${3:-fwd}; NEW=${NEW:-p4j-dw}
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window" >> "$LOG"; sleep 180; done
arms=""
for p in ${PRESETS:-runs lite mix fast strong auto}; do
  if [ "$ORD" = rev ]; then arms="$arms $NEW-$p p4j-r6fix-$p p4j-r6fix-aa-$p"; else arms="$arms p4j-r6fix-$p $NEW-$p p4j-r6fix-aa-$p"; fi
done
arms="$arms ${REFS-c18}"
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') order $ORD threads ${THREADS:-1}" >> "$LOG"
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=${THREADS:-1} bash "$H/probes-v/bench_alt.sh" "$B" "$ROWS" \
    /private/tmp/claude-501/s/022577916842/scratchpad/dw/bench-$ORD $arms 2>> "$LOG"
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
echo "BENCH DONE" >> "$LOG"
