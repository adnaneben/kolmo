#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): new file, not Codex code (probes-en/session4t.sh for lane IL). One FINAL 4T pw.py
# session of lane IL (pw_il.py, median of 3 walls), only while holding bench/locks/final-session.lock; RX and IL have
# 4T priority (ROUND8.md): the caller creates bench/locks/IL-wants-4T before the first 4T session and removes it after
# the last; this script waits for the quiet-window log to end in " end " and for the lock
# (a lock older than 90 minutes is stale: removed with a note in this session's log).
#   session4t_il.sh ROWS ORDER      ORDER: fwd or rev (PW_REVERSE=1)
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
QW=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
LOCK=$B/locks/final-session.lock
ROWS=$1; ORDER=$2
here=$(cd "$(dirname "$0")" && pwd)
while :; do
  if [ -d "$LOCK" ] && [ -n "$(find "$LOCK" -maxdepth 0 -mmin +90 2>/dev/null)" ]; then
    echo "# stale lock removed $(date -u +%FT%TZ): $(cat "$LOCK/owner" 2>/dev/null)"; rm -rf "$LOCK"
  fi
  if tail -n 1 "$QW" | grep -q " end "; then
    if mkdir "$LOCK" 2>/dev/null; then break; fi
  fi
  sleep 60
done
( while :; do echo "# load $(date -u +%T) $(uptime | sed 's/.*load averages*: //')"; sleep 60; done ) & SAMP=$!
trap 'kill $SAMP; rm -rf "$LOCK"' EXIT
echo "lane IL $(date -u +%FT%TZ) pw.py 4T session $ORDER" > "$LOCK/owner"
echo "# 4T session $ORDER start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
rev=""; [ "$ORDER" = rev ] && rev=1
PW_REVERSE=$rev python3 -I "$here/pw_il.py" 4 "$ROWS" /private/tmp/claude-501/s/022577916842/scratchpad/il/pw
echo "# 4T session $ORDER end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
