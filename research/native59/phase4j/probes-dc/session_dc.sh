#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane DC): new file, test only. One FINAL bench session of lane DC under the shared lock
# (ROUND8.md section 3.0): takes bench/locks/final-session.lock atomically (mkdir; refuses if it exists), writes the lane
# and UTC time into its owner file, runs probes-r7c/session.sh (bench.py BENCH_REPS=3 file by file, every arm of a file
# back to back; THR threads) or, with PW=1, probes-dc/pw_dc.py at THR threads, and removes the lock.
#   THR=1 session_dc.sh NAME ROWS TMP ARM...        PW=1 THR=4 session_dc.sh NAME ROWS TMP
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
H=$(cd "$(dirname "$0")/.." && pwd -P)
name=$1; rows=$2; tmp=$3; shift 3
lock=$B/locks/final-session.lock
mkdir "$lock" 2>/dev/null || { echo "lock held: $(cat "$lock/owner" 2>/dev/null)"; exit 2; }
echo "lane DC $(date -u +%FT%TZ) $name THR=${THR:-1}" > "$lock/owner"
trap 'rm -rf "$lock"' EXIT
echo "# lock taken $(date -u +%FT%TZ) $(uptime | sed 's/.*load averages*: //')"
if [ "${PW:-0}" = 1 ]; then
  python3 "$H/probes-dc/pw_dc.py" "${THR:-1}" "$rows" "$tmp"
else
  THR=${THR:-1} bash "$H/probes-r7c/session.sh" "$rows" "$tmp" "$@"
fi
echo "# lock released $(date -u +%FT%TZ) $(uptime | sed 's/.*load averages*: //')"
