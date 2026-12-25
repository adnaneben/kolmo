#!/bin/sh
# CLAUDE 2026-12-25 (lane DR): one bench.py session (BENCH_REPS=3, KW_THREADS=1, the 30 panel files), arms alternated
# file by file (probes-v/bench_alt.sh), under the final-session lock. ORDER fwd: rf, base, new, A/A; rev: new, base,
# rf, A/A (the A/A arm stays last, as in R6-measure).
#   session.sh ROWS LOG ORDER NEW BASE PRESETS...
set -u
H=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_4d2a5633-09b-3/research/native59/phase4j
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
L=$B/locks/final-session.lock
ROWS=$1; LOG=$2; ORD=$3; NEW=$4; BASE=$5; shift 5
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window" >> "$LOG"; sleep 120; done
while [ -e "$B/locks/EP-wants-4T" ] && false; do sleep 60; done   # 1T sessions are not blocked by EP's 4T flag
until mkdir "$L" 2>/dev/null; do echo "lock busy: $(cat $L/owner 2>/dev/null)" >> "$LOG"; sleep 60; done
echo "DR $(date -u +%FT%TZ) bench.py 1T session $ORD" > "$L/owner"
trap 'rm -rf "$L"' EXIT
arms=""
for p in "$@"; do
  if [ "$ORD" = rev ]; then arms="$arms $NEW-$p $BASE-$p p4j-rf-$p $NEW-aa-$p"; else arms="$arms p4j-rf-$p $BASE-$p $NEW-$p $NEW-aa-$p"; fi
done
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') order $ORD arms $arms" >> "$LOG"
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" "$ROWS" \
    /private/tmp/claude-501/s/022577916842/scratchpad/dr/bench-$ORD $arms 2>> "$LOG"
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
echo "BENCH DONE" >> "$LOG"
