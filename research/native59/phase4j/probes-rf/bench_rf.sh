#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, not Codex code. Lane RF's bench session: bench.py BENCH_REPS=3 at one thread,
# the 30 panel files, p4j-r5 and p4j-rf back to back for every preset (runs, lite, mix, fast, strong, auto), with the
# A/A arms p4j-r5-lite-aa-rf and p4j-r5-fast-aa-rf (bench/codecs.d/p4j-rf.json), alternated file by file by
# probes-v/bench_alt.sh (order reversed on every other file). Waits for the quiet-window log to end in " end ".
#   sh probes-rf/bench_rf.sh LOG
here=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LOG=$1
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window" >> "$LOG"; sleep 180; done
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$here/probes-v/bench_alt.sh" "$B" "$B/rows-p4j-rf.tsv" \
    /private/tmp/claude-501/s/022577916842/scratchpad/rf/bench \
    p4j-r5-runs p4j-rf-runs p4j-r5-lite p4j-rf-lite p4j-r5-lite-aa-rf p4j-r5-mix p4j-rf-mix \
    p4j-r5-fast p4j-rf-fast p4j-r5-fast-aa-rf p4j-r5-strong p4j-rf-strong p4j-r5-auto p4j-rf-auto 2>> "$LOG"
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
echo "BENCH DONE" >> "$LOG"
