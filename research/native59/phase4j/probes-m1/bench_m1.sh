#!/bin/sh
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code (lane P0's bench_p0.sh with lane M1's arms). One bench session:
# bench.py BENCH_REPS=3, one thread, the 30 panel files, for every preset p4j-r6p0 (the base, re-measured), p4j-m1 and
# an A/A arm (p4j-r6p0 again as p4j-r6p0-PRESET-aa-m1, codecs.d/p4j-m1.json), arms alternated file by file by
# probes-v/bench_alt.sh (order reversed on every other file). ORDER=rev puts p4j-m1 first in each triple.
#   sh bench_m1.sh ROWS LOG [rev]
H=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
ROWS=$1; LOG=$2; ORD=${3:-fwd}
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window" >> "$LOG"; sleep 180; done
arms=""
for p in runs lite mix fast strong auto; do
  if [ "$ORD" = rev ]; then arms="$arms p4j-m1-$p p4j-r6p0-$p p4j-r6p0-$p-aa-m1"; else arms="$arms p4j-r6p0-$p p4j-m1-$p p4j-r6p0-$p-aa-m1"; fi
done
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') order $ORD" >> "$LOG"
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" "$ROWS" \
    /private/tmp/claude-501/s/022577916842/scratchpad/m1/bench-$ORD $arms 2>> "$LOG"
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
echo "BENCH DONE" >> "$LOG"
