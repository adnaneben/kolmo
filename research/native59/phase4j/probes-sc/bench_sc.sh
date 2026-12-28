#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file, not Codex code (probes-r9/stack_chain.sh for lane SC). Lane SC's FINAL sessions:
#   1T: bench.py BENCH_REPS=3, KW_THREADS=1, the 30 panel files, arms alternated file by file (probes-v/bench_alt.sh,
#       order reversed on every other file), two sessions in opposite arm orders. Arms: p4j-r9 (base) and p4j-sc for
#       all six presets, back to back per preset; p4j-sc-b0-fast (the base rebuilt this session); the A/A arm
#       p4j-r9-aa-fast (a byte copy of the base); c18 (F1) and bsc (F4). Rows bench/rows-p4j-sc.tsv (session 1) and
#       bench/rows-p4j-sc-2.tsv (session 2, reversed).
#   4T: probes-sc/pw_sc.py at 4 threads, 5 runs per direction (median), two sessions (PW_REVERSE 0 / 1). Rows
#       bench/pw-p4j-sc-T4.tsv and bench/pw-p4j-sc-T4-rev.tsv.
#   1Tpw: the same pw_sc.py at 1 thread, 3 runs, one session (per-file peaks, ru_maxrss and footprint): bench/pw-p4j-sc-T1.tsv
# Shared-slot rules (ROUND10.md 3.0, the task): each group runs only while this script holds
# bench/locks/final-session.lock (mkdir; owner file "SC <UTC> ..."; quiet-request written while held); a lock older
# than 90 minutes is stale and removed with a note in the log; no 4T group starts while any bench/locks/*-wants-4T
# exists (SQ has priority for 4T). Every session waits for the quiet-window log to end in " end ", for the
# proof-suite lock to be absent (no heavy proof job of any lane running) and for load1 < 3.
#   bash probes-sc/bench_sc.sh [1T] [4T] [1Tpw]
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks/final-session.lock
H=$(cd "$(dirname "$0")/.." && pwd)
S=/private/tmp/claude-501/s/022577916842/scratchpad/sc
L=$H/probes-sc/logs
mkdir -p $S $L
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window $(date -u +%FT%TZ)"; sleep 180; done; }
ld() { sysctl -n vm.loadavg; }
lowload() { # wait (at most 30 minutes) for load1 < 3 and no proof-suite lock; then start, and the log says so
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
    if mkdir "$LK" 2>/dev/null; then echo "SC $(date -u +%FT%TZ) $1 final session" > "$LK/owner"; echo "SC $(date -u +%FT%TZ): lane SC FINAL $1 session; please start no new jobs" > "$B/locks/quiet-request"; echo "lock taken $(date -u +%FT%TZ)"; return; fi
    age=$(( $(date +%s) - $(stat -f %m "$LK") ))
    if [ $age -gt 5400 ]; then echo "STALE LOCK removed (age ${age}s, owner: $(cat "$LK/owner" 2>/dev/null)) $(date -u +%FT%TZ)"; rm -rf "$LK"; continue; fi
    echo "lock held by $(cat "$LK/owner" 2>/dev/null), age ${age}s $(date -u +%FT%TZ)"; sleep 120
  done
}
give() { # only a lock this script holds (owner "SC ..."); safe to call twice
  if [ -d "$LK" ] && grep -q '^SC ' "$LK/owner" 2>/dev/null; then
    grep -q '^SC ' "$B/locks/quiet-request" 2>/dev/null && rm -f "$B/locks/quiet-request"
    rm -rf "$LK"; echo "lock released $(date -u +%FT%TZ)"; fi; }
trap give EXIT
groups=${*:-1T 4T}
for g in $groups; do
if [ $g = 1T ]; then
  arms_fwd=()
  for p in runs lite mix fast strong auto; do arms_fwd+=(p4j-r9-$p p4j-sc-$p); done
  arms_fwd+=(p4j-sc-b0-fast p4j-r9-aa-fast c18 bsc)
  arms_rev=(); for ((i=${#arms_fwd[@]}-1;i>=0;i--)); do arms_rev+=("${arms_fwd[i]}"); done
  for k in 1 2; do
    qw; take 1T; lowload
    if [ $k = 1 ]; then arms=("${arms_fwd[@]}"); rows=$B/rows-p4j-sc.tsv; else arms=("${arms_rev[@]}"); rows=$B/rows-p4j-sc-2.tsv; fi
    echo "SC $(date -u +%FT%TZ) 1T final session $k" > "$LK/owner"
    echo "bench session $k start $(date -u +%FT%TZ) load $(ld)"
    cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" \
        "$rows" "$S/bench-$k" "${arms[@]}" 2> "$L/bench-1T-$k.log"
    echo "bench session $k end $(date -u +%FT%TZ) load $(ld)"
    give
  done
fi
if [ $g = 4T ]; then
  for k in a b; do
    qw; take 4T; lowload
    rev=0; rows=$B/pw-p4j-sc-T4.tsv; [ $k = b ] && { rev=1; rows=$B/pw-p4j-sc-T4-rev.tsv; }
    echo "SC $(date -u +%FT%TZ) 4T final session $k" > "$LK/owner"
    echo "pw 4T session $k start $(date -u +%FT%TZ) load $(ld)"
    PW_RUNS=5 PW_REVERSE=$rev python3 -I "$H/probes-sc/pw_sc.py" 4 "$rows" "$S/pw-$k" > "$L/pw-4T-$k.log" 2>&1
    echo "pw 4T session $k end rc=$? $(date -u +%FT%TZ) load $(ld)"
    give
  done
fi
if [ $g = 1Tpw ]; then
  qw; take 1T; lowload
  echo "SC $(date -u +%FT%TZ) 1T pw (peaks) session" > "$LK/owner"
  echo "pw 1T start $(date -u +%FT%TZ) load $(ld)"
  PW_RUNS=3 python3 -I "$H/probes-sc/pw_sc.py" 1 "$B/pw-p4j-sc-T1.tsv" "$S/pw-1" > "$L/pw-1T.log" 2>&1
  echo "pw 1T end rc=$? $(date -u +%FT%TZ) load $(ld)"
  give
fi
done
