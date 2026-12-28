#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, proof only. Base proof of ROUND10.md 3.0 for a lane without a codec change:
# panel_cmp.sh p4j-r9 (REF) against p4j-sq (NEW) at policies 7-12 and threads 1 2 3 4 8 16 on the 30-file panel
# (bench/panel-quick.tsv + panel-rest.tsv), as 3 jobs (policies 7-8, 9-10, 11-12) under bench/locks/proof-suite.lock
# (mkdir mutex, owner "SQ <UTC> ..."; stale after 90 minutes). Waits while an official timing runs and while another
# lane holds the lock or a final session. Logs: probes-sq/logs/panel_cmp-P.log; summary line per job in panel_cmp.log.
#   sh probes-sq/proofs_sq.sh
H=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench; LK=$B/locks
S=/private/tmp/claude-501/s/022577916842/scratchpad/sq
LOG=$H/probes-sq/logs
now() { date -u +%Y-%m-%dT%H:%M:%SZ; }
echo "# proofs_sq begin $(now)" >> $LOG/panel_cmp.log
while :; do
  if ! tail -1 $V/evidence/quiet-window.log | grep -q ' end '; then sleep 120; continue; fi
  if [ -d $LK/final-session.lock ] || [ -f $LK/quiet-request ]; then sleep 60; continue; fi
  if mkdir $LK/proof-suite.lock 2>/dev/null; then break; fi
  age=$(( $(date +%s) - $(stat -f %m $LK/proof-suite.lock 2>/dev/null || date +%s) ))
  if [ $age -gt 5400 ] && ! pgrep -f "$(cut -d' ' -f3 $LK/proof-suite.lock/owner 2>/dev/null)" >/dev/null 2>&1; then
    echo "# STALE proof-suite.lock removed (age ${age}s, owner $(cat $LK/proof-suite.lock/owner 2>/dev/null)) $(now)" >> $LOG/panel_cmp.log
    rm -rf $LK/proof-suite.lock; continue
  fi
  sleep 60
done
echo "SQ $(now) proofs_sq.sh panel_cmp p4j-r9 vs p4j-sq (3 jobs)" > $LK/proof-suite.lock/owner
trap 'rm -rf $LK/proof-suite.lock; echo "# proof-suite.lock released $(now)" >> $LOG/panel_cmp.log' EXIT
echo "# lock taken $(now) load $(uptime | sed 's/.*load averages*: //')" >> $LOG/panel_cmp.log
for P in "7 8" "9 10" "11 12"; do
  t=$(echo $P | tr ' ' '-')
  ( POLICIES="$P" THREADS="1 2 3 4 8 16" sh $H/panel_cmp.sh $B/bin/p4j-r9 $B/bin/p4j-sq $S/pc$t \
      $B/panel-quick.tsv $B/panel-rest.tsv > $LOG/panel_cmp-$t.log 2>&1; echo "policies $P rc=$? $(tail -1 $LOG/panel_cmp-$t.log)" >> $LOG/panel_cmp.log; rm -rf $S/pc$t ) &
done
wait
echo "# proofs_sq end $(now)" >> $LOG/panel_cmp.log
