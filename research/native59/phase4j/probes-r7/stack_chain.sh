#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code (probes-r6/stack_chain.sh for round 7). The stacking sessions of
# the round-7 integration (not the final quiet session R7-measure, which a separate step runs after the verifiers).
#   1T: bench.py BENCH_REPS=3, KW_THREADS=1, 30 panel files, arms alternated file by file (probes-v/bench_alt.sh, order
#       reversed on every other file), two sessions in opposite arm orders. Per preset (lite, mix, fast): p4j-r6fix
#       (base; = +EP and = DA alone: same machine code), p4j-r7-s1 (+GT), lane DW's own p4j-dw (DW alone), lane DR's
#       own p4j-dr (DR alone; = DA + DR), p4j-r7-dwdr (DW + DR on the base = all three decoder lanes), p4j-r7-s2 (+DW),
#       p4j-r7-s3 (+DR; +DA = +DW, no code), p4j-r7 (+EN) and the A/A arm p4j-r6fix-aa; plus c18 once.
#   4T: probes-r7/pw_r7.py (median of 5 per file and arm, /usr/bin/time; encode and decode), presets 8 9 10: p4j-r6fix,
#       p4j-r7-s1, -s2, -s3, p4j-r7, c18 and the A/A arm p4j-r6fix-aa; two sessions (PW_REV=1 for the second).
# Shared-slot rules (the round's task text): each group of sessions runs only while this script holds the lock
# directory bench/locks/final-session.lock (mkdir; owner file with lane and UTC time); a lock older than 90 minutes is
# stale and removed with a note in the log; the 4T group does not take the lock while bench/locks/EP-wants-4T exists.
# Every step waits for the quiet-window log to end in " end ".
#   bash stack_chain.sh [1T] [4T]     (default both; rows bench/rows-p4j-r7-stack-{1,2}.tsv, bench/peaks-p4j-r7-stack-T4{a,b}.tsv)
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks/final-session.lock
H=$(cd "$(dirname "$0")/.." && pwd)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7
L=$H/probes-r7/logs
mkdir -p $S $L
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window $(date -u +%FT%TZ)"; sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
take() { # take the shared lock (4T: also wait while EP-wants-4T exists)
  while :; do
    if [ "$1" = 4T ] && [ -e "$B/locks/EP-wants-4T" ]; then echo "EP-wants-4T present $(date -u +%FT%TZ)"; sleep 120; continue; fi
    if mkdir "$LK" 2>/dev/null; then echo "R7 $(date -u +%FT%TZ) $1 stacking" > "$LK/owner"; echo "lock taken $(date -u +%FT%TZ)"; return; fi
    age=$(( $(date +%s) - $(stat -f %m "$LK") ))
    if [ $age -gt 5400 ]; then echo "STALE LOCK removed (age ${age}s, owner: $(cat "$LK/owner" 2>/dev/null)) $(date -u +%FT%TZ)"; rm -rf "$LK"; continue; fi
    echo "lock held by $(cat "$LK/owner" 2>/dev/null), age ${age}s $(date -u +%FT%TZ)"; sleep 120
  done
}
give() { rm -rf "$LK"; echo "lock released $(date -u +%FT%TZ)"; }
groups=${*:-1T 4T}
for g in $groups; do
if [ $g = 1T ]; then
  arms_fwd=()
  for p in lite mix fast; do
    arms_fwd+=(p4j-r6fix-$p p4j-r7-s1-$p p4j-dw-$p p4j-dr-$p p4j-r7-dwdr-$p p4j-r7-s2-$p p4j-r7-s3-$p p4j-r7-$p p4j-r6fix-aa-$p)
  done
  arms_fwd+=(c18)
  arms_rev=(); for ((i=${#arms_fwd[@]}-1;i>=0;i--)); do arms_rev+=("${arms_fwd[i]}"); done
  qw; take 1T
  for k in 1 2; do
    qw
    if [ $k = 1 ]; then arms=("${arms_fwd[@]}"); else arms=("${arms_rev[@]}"); fi
    echo "R7 $(date -u +%FT%TZ) 1T stacking session $k" > "$LK/owner"
    echo "bench session $k start $(date -u +%FT%TZ) load $(ld)"
    cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" \
        "$B/rows-p4j-r7-stack-$k.tsv" "$S/bench-$k" "${arms[@]}" 2> "$L/stack-bench-$k.log"
    echo "bench session $k end $(date -u +%FT%TZ) load $(ld)"
  done
  give
fi
if [ $g = 4T ]; then
  PWA="r7s1=$B/bin/p4j-r7-s1 r7s2=$B/bin/p4j-r7-s2 r7s3=$B/bin/p4j-r7-s3 r7=$B/bin/p4j-r7"
  qw; take 4T
  for k in a b; do
    qw
    rev=0; [ $k = b ] && rev=1
    echo "R7 $(date -u +%FT%TZ) 4T stacking session $k" > "$LK/owner"
    echo "pw 4T session $k start $(date -u +%FT%TZ) load $(ld)"
    PW_PRESETS="8 9 10" PW_ARMS="$PWA" PW_DEC=1 PW_RUNS=5 PW_REV=$rev python3 -I "$H/probes-r7/pw_r7.py" 4 \
        "$B/peaks-p4j-r7-stack-T4$k.tsv" "$S/pw-$k" > "$L/stack-pw4-$k.log" 2>&1
    echo "pw 4T session $k end $(date -u +%FT%TZ) load $(ld) rc=$?"
  done
  give
fi
done
echo "STACK CHAIN DONE $(date -u +%FT%TZ)"
