#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): new file, not Codex code (probes-r9/stack_chain.sh for round 10). The stacking sessions
# of the round-10 integration (ROUND10.md section 5 steps 2-4; not the final quiet session R10-measure, which a separate
# step runs after the verifiers). Only lane SC changed codec code; LC (step-0 NO-GO) and LS (step-1 gate NO-GO) changed
# none and are recorded, not merged, so +LC = the base and SC+LC = SC = the integrated build (p4j-r10, text identical to
# p4j-sc). p4j-lc is LC's own build (text identical to p4j-r9) and stands for "LC" in the stack.
#   1T: bench.py BENCH_REPS=3, KW_THREADS=1, 30 panel files, arms alternated file by file (probes-v/bench_alt.sh, order
#       reversed on every other file), two sessions in opposite arm orders. Per preset (lite, mix, fast): p4j-r9 (base),
#       p4j-sc (SC alone = SC+LC), p4j-lc (LC alone), p4j-r10 (integrated), p4j-r9-aa (A/A arm, byte copy of p4j-r9);
#       plus p4j-r10-b0-fast (the base rebuilt this session), c18 (F1) and bsc (F4).
#   4T: probes-r10/pw_r10.py (median of 5 walls per file and arm, /usr/bin/time; encode and decode), presets 8 9 10:
#       p4j-r9 (base), p4j-sc, p4j-r10, c18 and the A/A arm p4j-r9-aa; two sessions (PW_REV=1 for the second).
# Shared-slot rules (the task, ROUND10.md 3.0): each group runs only while this script holds
# bench/locks/final-session.lock (mkdir; owner file "R10 <UTC> ..."; quiet-request written while held); a lock older
# than 90 minutes is stale and removed with a note in the log; the 4T group does not take the lock while any
# bench/locks/*-wants-4T exists. Every session waits for the quiet-window log to end in " end ", for the proof-suite lock
# to be absent and for load1 < 3 (at most 30 minutes, then it starts and the log says so).
#   bash probes-r10/stack_chain.sh [1T] [4T]   (rows bench/rows-p4j-r10-stack-{1,2}.tsv, bench/peaks-p4j-r10-stack-T4{a,b}.tsv)
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks/final-session.lock
H=$(cd "$(dirname "$0")/.." && pwd)
S=/private/tmp/claude-501/s/022577916842/scratchpad/R10
L=$H/probes-r10/logs
mkdir -p $S $L
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window $(date -u +%FT%TZ)"; sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
lowload() {
  local k=0
  while [ $k -lt 30 ]; do
    l1=$(sysctl -n vm.loadavg | awk '{print $2}')
    if awk -v l="$l1" 'BEGIN{exit !(l < 3)}' && [ ! -d "$B/locks/proof-suite.lock" ]; then return; fi
    echo "load1 $l1 or proof-suite lock present, waiting $(date -u +%FT%TZ)"; sleep 60; k=$((k+1))
  done
  echo "load1 still >= 3 or proof lock after 30 minutes $(date -u +%FT%TZ): starting anyway"
}
take() {
  while :; do
    if [ "$1" = 4T ] && ls "$B"/locks/*-wants-4T >/dev/null 2>&1; then echo "wants-4T present $(date -u +%FT%TZ)"; sleep 120; continue; fi
    if mkdir "$LK" 2>/dev/null; then echo "R10 $(date -u +%FT%TZ) $1 stacking" > "$LK/owner"; echo "R10 $(date -u +%FT%TZ): lane R10 $1 stacking session; please start no new jobs" > "$B/locks/quiet-request"; echo "lock taken $(date -u +%FT%TZ)"; return; fi
    age=$(( $(date +%s) - $(stat -f %m "$LK") ))
    if [ $age -gt 5400 ]; then echo "STALE LOCK removed (age ${age}s, owner: $(cat "$LK/owner" 2>/dev/null)) $(date -u +%FT%TZ)"; rm -rf "$LK"; continue; fi
    echo "lock held by $(cat "$LK/owner" 2>/dev/null), age ${age}s $(date -u +%FT%TZ)"; sleep 120
  done
}
give() { # only a lock this script holds (owner "R10 ..."); safe to call twice (explicitly and from the EXIT trap)
  if [ -d "$LK" ] && grep -q '^R10 ' "$LK/owner" 2>/dev/null; then
    grep -q '^R10 ' "$B/locks/quiet-request" 2>/dev/null && rm -f "$B/locks/quiet-request"
    rm -rf "$LK"; echo "lock released $(date -u +%FT%TZ)"; fi; }
trap give EXIT
groups=${*:-1T 4T}
for g in $groups; do
if [ $g = 1T ]; then
  arms_fwd=()
  for p in lite mix fast; do arms_fwd+=(p4j-r9-$p p4j-sc-$p p4j-lc-$p p4j-r10-$p p4j-r9-aa-$p); done
  arms_fwd+=(p4j-r10-b0-fast c18 bsc)
  arms_rev=(); for ((i=${#arms_fwd[@]}-1;i>=0;i--)); do arms_rev+=("${arms_fwd[i]}"); done
  qw; take 1T
  for k in 1 2; do
    qw; lowload
    if [ $k = 1 ]; then arms=("${arms_fwd[@]}"); else arms=("${arms_rev[@]}"); fi
    echo "R10 $(date -u +%FT%TZ) 1T stacking session $k" > "$LK/owner"
    echo "bench session $k start $(date -u +%FT%TZ) load $(ld)"
    cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" \
        "$B/rows-p4j-r10-stack-$k.tsv" "$S/bench-$k" "${arms[@]}" 2> "$L/stack-bench-$k.log"
    echo "bench session $k end $(date -u +%FT%TZ) load $(ld)"
  done
  give
fi
if [ $g = 4T ]; then
  PWA="sc=$B/bin/p4j-sc r10=$B/bin/p4j-r10"
  qw; take 4T
  for k in a b; do
    qw; lowload
    rev=0; [ $k = b ] && rev=1
    echo "R10 $(date -u +%FT%TZ) 4T stacking session $k" > "$LK/owner"
    echo "pw 4T session $k start $(date -u +%FT%TZ) load $(ld)"
    PW_PRESETS="8 9 10" PW_ARMS="$PWA" PW_DEC=1 PW_RUNS=5 PW_REV=$rev python3 -I "$H/probes-r10/pw_r10.py" 4 \
        "$B/peaks-p4j-r10-stack-T4$k.tsv" "$S/pw-$k" > "$L/stack-pw4-$k.log" 2>&1; rc=$?
    echo "pw 4T session $k end $(date -u +%FT%TZ) load $(ld) rc=$rc"
  done
  give
fi
done
echo "STACK CHAIN DONE $(date -u +%FT%TZ)"
