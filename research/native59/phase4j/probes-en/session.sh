#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): new file, not Codex code. One FINAL bench.py session of lane EN (ROUND7.md section 3:
# BENCH_REPS=3, old and new alternated file by file with lane V's probes-v/bench_alt.sh, an A/A arm, load logged per
# file), run only while holding the shared lock bench/locks/final-session.lock (created with mkdir; owner file with the
# lane and the UTC time; removed at the end, also on failure). Waits for the quiet-window log to end in " end " and for
# load1 below MAXLOAD (default 4) before taking the lock.
#   session.sh ROWS ORDER       ORDER: fwd (p4j-en first in each pair) or rev (the list reversed)
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
QW=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
LOCK=$B/locks/final-session.lock
ROWS=$1; ORDER=$2
here=$(cd "$(dirname "$0")/.." && pwd)
arms=()
for p in runs lite mix fast strong auto; do arms+=("p4j-en-$p" "p4j-r6fix-$p"); done
arms+=("p4j-en-aa-lite")
if [ "$ORDER" = rev ]; then rev=(); for ((i=${#arms[@]}-1;i>=0;i--)); do rev+=("${arms[i]}"); done; arms=("${rev[@]}"); fi
load1() { uptime | sed 's/.*load averages*: //' | awk '{print $1}'; }
while :; do
  if tail -n 1 "$QW" | grep -q " end " && awk -v l="$(load1)" -v m="${MAXLOAD:-4}" 'BEGIN{exit !(l<m)}'; then
    if mkdir "$LOCK" 2>/dev/null; then break; fi
  fi
  sleep 60
done
trap 'rm -rf "$LOCK"' EXIT
echo "EN $(date -u +%FT%TZ) bench.py 1T session $ORDER" > "$LOCK/owner"
echo "# session $ORDER start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
cat "$B/panel-quick.tsv" "$B/panel-rest.tsv" |
  BENCH_REPS=3 KW_THREADS=1 bash "$here/probes-v/bench_alt.sh" "$B" "$ROWS" /private/tmp/claude-501/s/022577916842/scratchpad/en/bench "${arms[@]}"
echo "# session $ORDER end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
