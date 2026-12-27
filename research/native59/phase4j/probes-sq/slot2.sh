#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only. SQ's slot 2 (ROUND10.md lane SQ): two FINAL 1T bench.py
# sessions (session.sh: BENCH_REPS=3, KW_THREADS=1, all arms of one file back to back; session 2 in reversed arm order,
# the A/A arm last in both) under bench/locks/final-session.lock with bench/locks/quiet-request written. Arms: p4j-r9
# lite/mix/fast/strong (the base, re-measured back to back), the 1 MiB oracle p4j-sq-o1m at the same four presets, the
# HT arm p4j-sq-ht-fast and -lite (decision 9), p4j-sq-fast (895f715b rebuilt today, text identical to p4j-r9: the
# same-day control) and the A/A arm p4j-r9-aa-fast (byte copy of p4j-r9). Rows bench/rows-p4j-sq.tsv (forward) and
# bench/rows-p4j-sq-rev.tsv (reversed). Waits for: no official timing, no *-wants-4T of another lane holding the lock
# (not needed for 1T), no proof-suite lock, load1 < 3.
#   bash probes-sq/slot2.sh
set -u
H=$(cd "$(dirname "$0")" && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks
S=/private/tmp/claude-501/s/022577916842/scratchpad/sq
LOG=$H/logs/slot2.log
mkdir -p $S
L() { uptime | sed 's/.*load averages*: //'; }
now() { date -u +%Y-%m-%dT%H:%M:%SZ; }
gate() {
  while ! tail -1 $V/evidence/quiet-window.log | grep -q ' end '; do echo "# gate: official timing running $(now)"; sleep 120; done
  while [ -d $LK/proof-suite.lock ]; do echo "# gate: proof suite running ($(cat $LK/proof-suite.lock/owner 2>/dev/null)) $(now)"; sleep 60; done
  while [ "$(L | cut -d' ' -f1 | cut -d. -f1)" -ge 3 ]; do echo "# gate: load $(L) $(now)"; sleep 60; done
}
exec >> $LOG 2>&1
echo "# slot2 begin $(now) load $(L)"
gate   # CLAUDE 2026-12-27 (lane SQ): do not hold the lock while a proof suite runs (other lanes' 1T slots come first)
while ! mkdir $LK/final-session.lock 2>/dev/null; do
  age=$(( $(date +%s) - $(stat -f %m $LK/final-session.lock 2>/dev/null || date +%s) ))
  echo "# lock held by $(cat $LK/final-session.lock/owner 2>/dev/null), age ${age}s $(now)"
  if [ $age -gt 5400 ]; then echo "# STALE lock removed (age ${age}s, owner $(cat $LK/final-session.lock/owner 2>/dev/null)) $(now)"; rm -rf $LK/final-session.lock; continue; fi
  sleep 60
done
echo "SQ $(now) slot 2 (1T bench.py, both orders)" > $LK/final-session.lock/owner
echo "SQ $(now): lane SQ FINAL 1T bench session; please start no new jobs" > $LK/quiet-request
cleanup() { rm -f $LK/quiet-request; rm -rf $LK/final-session.lock; echo "# locks removed $(now) load $(L)"; }
trap cleanup EXIT
ARMS="p4j-r9-lite p4j-sq-o1m-lite p4j-r9-mix p4j-sq-o1m-mix p4j-r9-fast p4j-sq-o1m-fast p4j-sq-ht-fast p4j-sq-ht-lite p4j-r9-strong p4j-sq-o1m-strong p4j-sq-fast"
REV=$(echo $ARMS | tr ' ' '\n' | tail -r | tr '\n' ' ')
# CLAUDE 2026-12-27 (lane SQ): SQ's own byte jobs (bytes_sq.py) stop at the lock; wait for the encode or decode in flight.
while pgrep -f "nice -n 10 /usr/bin/time -l" >/dev/null; do echo "# gate: bytes_sq job in flight $(now)"; sleep 20; done
gate
echo "# session 1 (forward) start $(now) $(L)"
bash $H/session.sh $B/rows-p4j-sq.tsv $S/s1 $ARMS p4j-r9-aa-fast; rc=$?
echo "# session 1 end $(now) rc=$rc $(L)"
gate
echo "# session 2 (reversed) start $(now) $(L)"
bash $H/session.sh $B/rows-p4j-sq-rev.tsv $S/s2 $REV p4j-r9-aa-fast; rc=$?
echo "# session 2 end $(now) rc=$rc $(L)"
rm -rf $S/s1 $S/s2
echo "# slot2 done $(now)"
