#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): test only. Lane HW's pw.py sessions (probes-hw/pw_hw.py: walls, median of 3, and per-file
# peaks, max of 3) at 1T and at 4T, each forward and reversed (PW_REVERSE=1), every one under
# bench/locks/final-session.lock with bench/locks/quiet-request written, load1 < 3, no proof suite running, the
# quiet-window log ending in " end ", and (4T only) no bench/locks/*-wants-4T file present (IK and BW first).
# Rows: bench/pw-p4j-hw-T{1,4}{,-rev}.tsv.
H=$(cd "$(dirname "$0")/.." && pwd -P)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
T=/private/tmp/claude-501/s/022577916842/scratchpad/hw/pw
L=$H/probes-hw/logs
lock=$B/locks/final-session.lock
take() { # THREADS
  while :; do
    if tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " && [ ! -e "$B/locks/proof-suite.lock" ] \
       && awk -v l="$(sysctl -n vm.loadavg | awk '{print $2}')" 'BEGIN{exit !(l < 3)}' \
       && { [ "$1" = 1 ] || ! ls "$B"/locks/*-wants-4T > /dev/null 2>&1; } && mkdir "$lock" 2>/dev/null; then break; fi
    sleep 60
  done
  echo "HW $(date -u +%FT%TZ) pw_hw.py ${1}T session" > "$lock/owner"
  echo "HW $(date -u +%FT%TZ): FINAL ${1}T pw.py session running, please keep the machine quiet" > "$B/locks/quiet-request"
}
give() { rm -f "$B/locks/quiet-request"; rm -rf "$lock"; }
trap give EXIT
mkdir -p "$T"
for t in ${PW_THREADS:-1 4}; do
  for rev in ${PW_ORDERS:-0 1}; do
    sfx=""; [ $rev = 1 ] && sfx="-rev"
    take $t
    echo "# T=$t rev=$rev lock taken $(date -u +%FT%TZ) $(sysctl -n vm.loadavg)"
    PW_REVERSE=$rev python3 "$H/probes-hw/pw_hw.py" $t "$B/pw-p4j-hw-T$t$sfx.tsv" "$T"
    echo "# T=$t rev=$rev lock released $(date -u +%FT%TZ) $(sysctl -n vm.loadavg)"
    give
  done
done
