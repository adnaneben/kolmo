#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): new file, not Codex code. One FINAL 4T pw.py session of lane EN (pw_en.py, median of 3
# walls), only while holding bench/locks/final-session.lock, never while bench/locks/EP-wants-4T exists (ROUND7.md:
# EP above all), the quiet-window log ending in " end " and load1 under 3 when it starts.
#   session4t.sh ROWS ORDER      ORDER: fwd or rev (PW_REVERSE=1)
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
QW=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
LOCK=$B/locks/final-session.lock
ROWS=$1; ORDER=$2
here=$(cd "$(dirname "$0")" && pwd)
load1() { uptime | sed 's/.*load averages*: //' | awk '{print $1}'; }
while :; do
  if [ ! -e "$B/locks/EP-wants-4T" ] && tail -n 1 "$QW" | grep -q " end " &&
     awk -v l="$(load1)" 'BEGIN{exit !(l<3)}'; then
    if mkdir "$LOCK" 2>/dev/null; then break; fi
  fi
  sleep 60
done
( while :; do echo "# load $(date -u +%T) $(uptime | sed 's/.*load averages*: //')"; sleep 60; done ) & SAMP=$!
trap 'kill $SAMP; rm -rf "$LOCK"' EXIT
echo "EN $(date -u +%FT%TZ) pw.py 4T session $ORDER" > "$LOCK/owner"
echo "# 4T session $ORDER start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
rev=""; [ "$ORDER" = rev ] && rev=1
PW_REVERSE=$rev python3 -I "$here/pw_en.py" 4 "$ROWS" /private/tmp/claude-501/s/022577916842/scratchpad/en/pw
echo "# 4T session $ORDER end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
