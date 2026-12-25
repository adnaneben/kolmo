#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, not Codex code. Lane G2's bench session, after probes-rf/bench_rf.sh: bench.py
# BENCH_REPS=3 at one thread, the 30 panel files, the base p4j-r6p0 and p4j-g2 back to back for every preset (runs,
# lite, mix, fast, strong, auto), p4j-r5's lite (the brief's "lite's panel encode within 0.3% of p4j-r5's") and the A/A
# arms p4j-r6p0-lite-aa-g2 and p4j-r6p0-fast-aa-g2 (bench/codecs.d/p4j-g2.json), alternated file by file by
# probes-v/bench_alt.sh (order reversed on every other file). ORDER=rev starts with the new arms (the second session).
# Waits for the quiet-window log to end in " end ".
#   sh probes-g2/bench_g2.sh ROWS LOG
here=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
ROWS=$1; LOG=$2
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window" >> "$LOG"; sleep 180; done
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
A="p4j-r6p0-runs p4j-g2-runs p4j-r6p0-lite p4j-g2-lite p4j-r6p0-lite-aa-g2 p4j-r5-lite p4j-r6p0-mix p4j-g2-mix
   p4j-r6p0-fast p4j-g2-fast p4j-r6p0-fast-aa-g2 p4j-r6p0-strong p4j-g2-strong p4j-r6p0-auto p4j-g2-auto"
if [ "${ORDER:-}" = rev ]; then A=$(echo $A | tr ' ' '\n' | awk '{a[NR]=$0} END {for(i=NR;i>0;i--) print a[i]}' | tr '\n' ' '); fi
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$here/probes-v/bench_alt.sh" "$B" "$ROWS" \
    /private/tmp/claude-501/s/022577916842/scratchpad/g2/bench $A 2>> "$LOG"
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
echo "BENCH DONE" >> "$LOG"
