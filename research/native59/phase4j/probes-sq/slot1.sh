#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement only. SQ's slot 1 (ROUND10.md lane SQ; rules 3.0): two FINAL 4T
# pw sessions (pwsq.py, forward then reversed arm order) under bench/locks/final-session.lock, with
# bench/locks/quiet-request written and bench/locks/SQ-wants-4T created before the first session (SQ has 4T priority).
# Every session start waits for: the quiet-window log's last line containing " end " (no official timing), no
# proof-suite lock, load1 < 3. A load sampler logs uptime every 30 s. The locks are removed at the end (trap).
#   bash probes-sq/slot1.sh [SUFFIX]   rows bench/pw-p4j-sq-T4SUFFIX.tsv and -T4SUFFIX-rev.tsv ("" first, "b" the repeat)
# CLAUDE 2026-12-27 (lane SQ): the sampler also logs every other process above 50% CPU (another lane's job during the
# session = a disturbed session; the first slot's reversed session met two such jobs). The start gate for the repeat
# asks load1 < GATE_LOAD (default 3).
set -u
SFX=${1:-}
GL=${GATE_LOAD:-3}
H=$(cd "$(dirname "$0")" && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks
S=/private/tmp/claude-501/s/022577916842/scratchpad/sq
LOG=$H/logs/slot1$SFX.log
mkdir -p $S
L() { uptime | sed 's/.*load averages*: //'; }
now() { date -u +%Y-%m-%dT%H:%M:%SZ; }
gate() {
  while ! tail -1 $V/evidence/quiet-window.log | grep -q ' end '; do echo "# gate: official timing running $(now)"; sleep 120; done
  while [ -d $LK/proof-suite.lock ]; do echo "# gate: proof suite running ($(cat $LK/proof-suite.lock/owner 2>/dev/null)) $(now)"; sleep 60; done
  while [ "$(L | cut -d' ' -f1 | awk -v g=$GL '{print ($1 >= g)}')" = 1 ]; do echo "# gate: load $(L) $(now)"; sleep 60; done
}
exec >> $LOG 2>&1
echo "# slot1 begin $(now) load $(L)"
touch $LK/SQ-wants-4T
# take the lock (mkdir is atomic); a lock older than 90 minutes is stale
while ! mkdir $LK/final-session.lock 2>/dev/null; do
  age=$(( $(date +%s) - $(stat -f %m $LK/final-session.lock 2>/dev/null || date +%s) ))
  echo "# lock held by $(cat $LK/final-session.lock/owner 2>/dev/null), age ${age}s $(now)"
  if [ $age -gt 5400 ]; then echo "# STALE lock removed (age ${age}s, owner $(cat $LK/final-session.lock/owner 2>/dev/null)) $(now)"; rm -rf $LK/final-session.lock; continue; fi
  sleep 60
done
echo "SQ $(now) slot 1 (4T pw, both orders)" > $LK/final-session.lock/owner
echo "SQ $(now): lane SQ FINAL 4T pw session; please start no new jobs" > $LK/quiet-request
cleanup() { kill $SAMPLER 2>/dev/null; rm -f $LK/quiet-request; rm -rf $LK/final-session.lock; rm -f $LK/SQ-wants-4T; echo "# locks removed $(now) load $(L)"; }
trap cleanup EXIT
( while true; do echo "# load $(now) $(L)"; ps -Ao pcpu,etime,command -r | awk 'NR>1 && $1>50 && $0 !~ /p4j-|c18|pwsq|time -l/ {print "# other: " substr($0,1,120)}'; sleep 30; done ) & SAMPLER=$!
gate
echo "# pw T=4 forward start $(now) $(L)"
python3 $H/pwsq.py 4 $B/pw-p4j-sq-T4$SFX.tsv $S/pw4f; rc=$?
echo "# pw T=4 forward end $(now) rc=$rc $(L)"
[ $rc = 0 ] || exit $rc
sleep 60; gate
echo "# pw T=4 reversed start $(now) $(L)"
PW_REVERSE=1 python3 $H/pwsq.py 4 $B/pw-p4j-sq-T4$SFX-rev.tsv $S/pw4r; rc=$?
echo "# pw T=4 reversed end $(now) rc=$rc $(L)"
rm -rf $S/pw4f $S/pw4r
echo "# slot1 done $(now)"
exit $rc
