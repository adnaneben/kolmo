#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code (probes-sc/bench_sc.sh and probes-r10/peaks_r10.sh for lane M1).
# Lane M1's quiet sessions, each group under bench/locks/final-session.lock (mkdir; owner file "M1 <UTC> ..."; the
# quiet-request file written while held; a lock older than 90 minutes is stale and removed with a note):
#   peaks  probes-r7c/peaks.py: the 30 panel files x policies 7-12, decode and encode, 3 runs alternated, at 1 and 4
#          threads; binaries p4j-r10m1-b0 (claude/p4j-r10 3bd81304 rebuilt in this session under the same link name
#          p4j-r10m1: the control for freshly linked image pages), p4j-r10m1 (lane M1), p4j-r10 (the round's integrated
#          build, used since R10) and p4j-r9 (the round's base: decision 8's +16 KiB allowance is counted from it).
#          Rows probes-r10m1/logs/peaks-m1-T{1,4}-{d,c}.tsv; probes-r8/pkmin.py summaries against p4j-r10m1-b0, p4j-r10
#          and p4j-r9; probes-r10/pkabs.py absolute maxima.
#   bench  bench.py BENCH_REPS=3, KW_THREADS=1, the 30 panel files, arms alternated file by file (probes-v/bench_alt.sh),
#          two sessions in opposite arm orders: p4j-r10-lite, p4j-r10m1-lite, p4j-r10-fast, p4j-r10m1-fast and the A/A
#          arms p4j-r10-aa-lite, p4j-r10-aa-fast (byte copies of p4j-r10). Rows bench/rows-p4j-r10m1-{1,2}.tsv.
#   peaks9 (added after the first two groups) the 1T groups of `peaks` with three binaries all linked as p4j-r10m1:
#          p4j-r10m1-r9 (claude/p4j-r9 895f715b, the round's base, rebuilt under that name: text identical to p4j-r9),
#          p4j-r10m1-b0 and p4j-r10m1. Decision 8's allowance is counted from the base; this pair has no link-name
#          difference. Rows probes-r10m1/logs/peaks9-m1-T1-{d,c}.tsv.
# No 4T group starts while any bench/locks/*-wants-4T exists. Every group waits for the quiet-window log to end in
# " end ", for no proof-suite lock (no heavy proof job of any lane) and for load1 < 3 (at most 30 minutes).
#   bash probes-r10m1/quiet_m1.sh [peaks] [bench]
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks/final-session.lock
H=$(cd "$(dirname "$0")/.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/m1
L=$H/probes-r10m1/logs
mkdir -p "$S" "$L"
export TMPDIR=$S
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do echo "waiting for quiet window $(date -u +%FT%TZ)"; sleep 180; done; }
ld() { sysctl -n vm.loadavg; }
lowload() {
  local k=0
  while [ $k -lt 30 ]; do
    l1=$(sysctl -n vm.loadavg | awk '{print $2}')
    if awk -v l="$l1" 'BEGIN{exit !(l < 3)}' && [ ! -d "$B/locks/proof-suite.lock" ]; then return; fi
    echo "load1 $l1 or proof-suite lock present, waiting $(date -u +%FT%TZ)"; sleep 60; k=$((k+1))
  done
  echo "load1 still >= 3 or proof lock after 30 minutes $(date -u +%FT%TZ): starting anyway"
}
toucher=
take() { # $1: what (owner text)
  while :; do
    if mkdir "$LK" 2>/dev/null; then
      echo "M1 $(date -u +%FT%TZ) $1" > "$LK/owner"
      echo "M1 $(date -u +%FT%TZ): lane M1 quiet $1; please start no new jobs" > "$B/locks/quiet-request"
      ( while [ -d "$LK" ]; do sleep 600; grep -q '^M1 ' "$LK/owner" 2>/dev/null && touch "$LK"; done ) & toucher=$!
      echo "lock taken $(date -u +%FT%TZ)"; return; fi
    age=$(( $(date +%s) - $(stat -f %m "$LK") ))
    if [ $age -gt 5400 ]; then echo "STALE LOCK removed (age ${age}s, owner: $(cat "$LK/owner" 2>/dev/null)) $(date -u +%FT%TZ)"; rm -rf "$LK"; continue; fi
    echo "lock held by $(cat "$LK/owner" 2>/dev/null), age ${age}s $(date -u +%FT%TZ)"; sleep 120
  done
}
give() { # only a lock this script holds (owner "M1 ..."); safe to call twice
  [ -n "$toucher" ] && kill "$toucher" 2>/dev/null; toucher=
  if [ -d "$LK" ] && grep -q '^M1 ' "$LK/owner" 2>/dev/null; then
    grep -q '^M1 ' "$B/locks/quiet-request" 2>/dev/null && rm -f "$B/locks/quiet-request"
    rm -rf "$LK"; echo "lock released $(date -u +%FT%TZ)"; fi; }
trap give EXIT
BINS="$B/bin/p4j-r10m1-b0 $B/bin/p4j-r10m1 $B/bin/p4j-r10 $B/bin/p4j-r9"
for g in ${*:-peaks bench}; do
if [ "$g" = peaks ]; then
  for t in 1 4; do
    while [ $t = 4 ] && ls "$B"/locks/*-wants-4T >/dev/null 2>&1; do echo "wants-4T present $(date -u +%FT%TZ)"; sleep 120; done
    qw; take "peaks T$t"; lowload
    for s in d c; do
      echo "peaks T$t $s start $(date -u +%FT%TZ) load $(ld)"
      # shellcheck disable=SC2086
      python3 -I "$H/probes-r7c/peaks.py" "$L/peaks-m1-T$t-$s.tsv" $s $t 7,8,9,10,11,12 3 $BINS > "$L/peaks-m1-T$t-$s.log" 2>&1
      echo "peaks T$t $s end rc=$? $(date -u +%FT%TZ) load $(ld)"
    done
    give
    for s in d c; do
      for ref in p4j-r10m1-b0 p4j-r10 p4j-r9; do
        python3 -I "$H/probes-r8/pkmin.py" "$L/peaks-m1-T$t-$s.tsv" $ref > "$L/peaks-m1-T$t-$s.vs-$ref.min" 2>&1
      done
    done
  done
  python3 -I "$H/probes-r10/pkabs.py" "$L"/peaks-m1-T*-*.tsv > "$L/pkabs.txt" 2>&1
fi
if [ "$g" = peaks9 ]; then
  qw; take "peaks9 T1"; lowload
  for s in d c; do
    echo "peaks9 T1 $s start $(date -u +%FT%TZ) load $(ld)"
    python3 -I "$H/probes-r7c/peaks.py" "$L/peaks9-m1-T1-$s.tsv" $s 1 7,8,9,10,11,12 3 "$B/bin/p4j-r10m1-r9" "$B/bin/p4j-r10m1-b0" "$B/bin/p4j-r10m1" > "$L/peaks9-m1-T1-$s.log" 2>&1
    echo "peaks9 T1 $s end rc=$? $(date -u +%FT%TZ) load $(ld)"
  done
  give
fi
if [ "$g" = bench ]; then
  arms_fwd=(p4j-r10-lite p4j-r10m1-lite p4j-r10-fast p4j-r10m1-fast p4j-r10-aa-lite p4j-r10-aa-fast)
  arms_rev=(); for ((i=${#arms_fwd[@]}-1;i>=0;i--)); do arms_rev+=("${arms_fwd[i]}"); done
  for k in 1 2; do
    qw; take "bench 1T session $k"; lowload
    if [ $k = 1 ]; then arms=("${arms_fwd[@]}"); else arms=("${arms_rev[@]}"); fi
    rows=$B/rows-p4j-r10m1-$k.tsv
    echo "bench session $k start $(date -u +%FT%TZ) load $(ld) arms ${arms[*]}"
    cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" | BENCH_REPS=3 KW_THREADS=1 bash "$H/probes-v/bench_alt.sh" "$B" \
        "$rows" "$S/bench-$k" "${arms[@]}" 2> "$L/bench-1T-$k.log"
    echo "bench session $k end $(date -u +%FT%TZ) load $(ld)"
    give
  done
fi
done
echo "QUIET DONE $(date -u +%FT%TZ)"
