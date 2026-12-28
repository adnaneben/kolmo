#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code (probes-r8/stack_chain.sh for round 9). The stacking sessions of
# the round-9 integration (ROUND9.md section 5 steps 2-5; not the final quiet session R9-measure, which a separate
# step runs after the verifiers). BW, IK and IP changed no codec file (NO-GO, recorded, not merged), so +BW = +IK =
# +BW+IK = the base; p4j-bw is BW's own build (text identical to p4j-r8) and stands for "BW" and "BW+IK"; IK has no
# binary (its step-1 sort.c is only a patch), so "IK" is the base.
#   1T: bench.py BENCH_REPS=3, KW_THREADS=1, 30 panel files, arms alternated file by file (probes-v/bench_alt.sh, order
#       reversed on every other file), two sessions in opposite arm orders. Per preset (lite, mix, fast): p4j-r8 (base
#       = +BW = +IK), p4j-hw (HW alone), p4j-r9 (integrated), p4j-r8-aa (A/A arm, byte copy of p4j-r8); plus c18 and bsc
#       once (F1, F4). Tables: the 1T encode table for IK (base vs integrated: lite, mix, fast) and the 1T decode stack
#       (base, HW alone, integrated).
#   4T: probes-r9/pw_r9.py (median of 5 per file and arm, /usr/bin/time; encode and decode), presets 8 9 10: p4j-r8
#       (base = IK), p4j-bw (BW = BW+IK), p4j-hw, p4j-r9, c18 and the A/A arm p4j-r8-aa; two sessions (PW_REV=1 for the
#       second).
# Shared-slot rules: each group runs only while this script holds bench/locks/final-session.lock (mkdir; owner file
# with lane and UTC time; quiet-request written while held); a lock older than 90 minutes is stale and removed with a
# note in the log; the 4T group does not take the lock while any bench/locks/*-wants-4T exists. Every session waits
# for the quiet-window log to end in " end " and for load1 < 3.
#   bash stack_chain.sh [1T] [4T]   (rows bench/rows-p4j-r9-stack-{1,2}.tsv, bench/peaks-p4j-r9-stack-T4{a,b}.tsv)
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks/final-session.lock
H=$(cd "$(dirname "$0")/.." && pwd)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r9
L=$H/probes-r9/logs
mkdir -p $S $L
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window $(date -u +%FT%TZ)"; sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
lowload() { # wait (at most 20 minutes) for load1 < 3; the session then starts whatever the load, and the log says so
  local k=0
  while [ $k -lt 20 ]; do
    l1=$(sysctl -n vm.loadavg | awk '{print $2}')
    awk -v l="$l1" 'BEGIN{exit !(l < 3)}' && return
    echo "load1 $l1 >= 3, waiting $(date -u +%FT%TZ)"; sleep 60; k=$((k+1))
  done
  echo "load1 still >= 3 after 20 minutes $(date -u +%FT%TZ): starting anyway"
}
take() {
  while :; do
    if [ "$1" = 4T ] && ls "$B"/locks/*-wants-4T >/dev/null 2>&1; then echo "wants-4T present $(date -u +%FT%TZ)"; sleep 120; continue; fi
    if mkdir "$LK" 2>/dev/null; then echo "R9 $(date -u +%FT%TZ) $1 stacking" > "$LK/owner"; : > "$B/locks/quiet-request"; echo "lock taken $(date -u +%FT%TZ)"; return; fi
    age=$(( $(date +%s) - $(stat -f %m "$LK") ))
    if [ $age -gt 5400 ]; then echo "STALE LOCK removed (age ${age}s, owner: $(cat "$LK/owner" 2>/dev/null)) $(date -u +%FT%TZ)"; rm -rf "$LK"; continue; fi
    echo "lock held by $(cat "$LK/owner" 2>/dev/null), age ${age}s $(date -u +%FT%TZ)"; sleep 120
  done
}
give() { # only a lock this script holds (owner "R9 ..."); safe to call twice (explicitly and from the EXIT trap)
  if [ -d "$LK" ] && grep -q '^R9 ' "$LK/owner" 2>/dev/null; then rm -f "$B/locks/quiet-request"; rm -rf "$LK"; echo "lock released $(date -u +%FT%TZ)"; fi; }
trap give EXIT
groups=${*:-1T 4T}
for g in $groups; do
if [ $g = 1T ]; then
  arms_fwd=()
  for p in lite mix fast; do arms_fwd+=(p4j-r8-$p p4j-hw-$p p4j-r9-$p p4j-r8-aa-$p); done
  arms_fwd+=(c18 bsc)
  arms_rev=(); for ((i=${#arms_fwd[@]}-1;i>=0;i--)); do arms_rev+=("${arms_fwd[i]}"); done
  qw; take 1T
  for k in 1 2; do
    qw; lowload
    if [ $k = 1 ]; then arms=("${arms_fwd[@]}"); else arms=("${arms_rev[@]}"); fi
    echo "R9 $(date -u +%FT%TZ) 1T stacking session $k" > "$LK/owner"
    echo "bench session $k start $(date -u +%FT%TZ) load $(ld)"
    cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" \
        "$B/rows-p4j-r9-stack-$k.tsv" "$S/bench-$k" "${arms[@]}" 2> "$L/stack-bench-$k.log"
    echo "bench session $k end $(date -u +%FT%TZ) load $(ld)"
  done
  give
fi
if [ $g = 4T ]; then
  PWA="bw=$B/bin/p4j-bw hw=$B/bin/p4j-hw r9=$B/bin/p4j-r9"
  qw; take 4T
  for k in a b; do
    qw; lowload
    rev=0; [ $k = b ] && rev=1
    echo "R9 $(date -u +%FT%TZ) 4T stacking session $k" > "$LK/owner"
    echo "pw 4T session $k start $(date -u +%FT%TZ) load $(ld)"
    PW_PRESETS="8 9 10" PW_ARMS="$PWA" PW_DEC=1 PW_RUNS=5 PW_REV=$rev python3 -I "$H/probes-r9/pw_r9.py" 4 \
        "$B/peaks-p4j-r9-stack-T4$k.tsv" "$S/pw-$k" > "$L/stack-pw4-$k.log" 2>&1; rc=$?
    echo "pw 4T session $k end $(date -u +%FT%TZ) load $(ld) rc=$rc"
  done
  give
fi
done
echo "STACK CHAIN DONE $(date -u +%FT%TZ)"
