#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): new file, test only (lane DC's probes-dc/session_dc.sh for lane HW). One FINAL bench.py
# session of lane HW under the shared lock (ROUND9.md section 3.0): waits until the quiet-window log ends in " end ",
# no proof suite runs (bench/locks/proof-suite.lock absent) and load1 < 3; takes bench/locks/final-session.lock
# atomically (mkdir), writes the lane and UTC time into its owner file and bench/locks/quiet-request, runs
# probes-r7c/session.sh (bench.py BENCH_REPS=3 file by file, every arm of a file back to back; THR threads), and
# removes both.
#   THR=1 session_hw.sh NAME ROWS TMP ARM...
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
H=$(cd "$(dirname "$0")/.." && pwd -P)
name=$1; rows=$2; tmp=$3; shift 3
lock=$B/locks/final-session.lock
l1() { sysctl -n vm.loadavg | awk '{print $2}'; }
while :; do
  if tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " && [ ! -e "$B/locks/proof-suite.lock" ] \
     && awk -v l="$(l1)" 'BEGIN{exit !(l < 3)}' && mkdir "$lock" 2>/dev/null; then break; fi
  sleep 60
done
echo "HW $(date -u +%FT%TZ) $name THR=${THR:-1} bench.py session ($(basename "$rows"))" > "$lock/owner"
echo "HW $(date -u +%FT%TZ): FINAL ${THR:-1}T bench.py session running, please keep the machine quiet" > "$B/locks/quiet-request"
trap 'rm -f "$B/locks/quiet-request"; rm -rf "$lock"' EXIT
echo "# lock taken $(date -u +%FT%TZ) $(sysctl -n vm.loadavg)"
THR=${THR:-1} bash "$H/probes-r7c/session.sh" "$rows" "$tmp" "$@"
echo "# lock released $(date -u +%FT%TZ) $(sysctl -n vm.loadavg)"
