#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane EL): new file, not Codex code (after probes-r7c/chain.sh). Lane EL's final bench sessions
# (plan/ROUND8.md 3.0): session 1 (1T, forward arm order: p4j-r7c, p4j-el, A/A p4j-r7c-aa last) and session 2 (1T,
# reverse order, A/A last), all six presets each, bench.py BENCH_REPS=3 through probes-r7c/session.sh (every arm of a file back to back,
# load logged per file). Each session holds bench/locks/final-session.lock (mkdir; owner file with lane and UTC time;
# removed at the end). Before each session it waits while an official timing runs (the quiet-window log's last line
# lacks " end "), while another lane holds the lock, while RX or IL wants a 4T slot (their 4T sessions go first), and
# while load1 is LOADMAX (default 4) or more.
# PAUSE="pgid...": lane EL's own proof jobs, stopped (SIGSTOP) while a session holds the lock, resumed after.
#   bash probes-el/chain_el.sh [SESSION...]     SESSION: 1 2 (default both)
set -u
H=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LK=$B/locks/final-session.lock
S=/private/tmp/claude-501/s/022577916842/scratchpad/el/bench
LOADMAX=${LOADMAX:-4}
mkdir -p $S
ld1() { uptime | sed 's/.*load averages*: //' | cut -d' ' -f1 | cut -d. -f1; }
gate() {
  while :; do
    if ! tail -1 $V/evidence/quiet-window.log | grep -q ' end '; then echo "# gate: timing running $(date -u +%H:%MZ)"; sleep 120; continue; fi
    if ls $B/locks/RX-wants-4T $B/locks/IL-wants-4T > /dev/null 2>&1; then echo "# gate: a 4T slot is wanted $(date -u +%H:%MZ)"; sleep 120; continue; fi
    if [ "$(ld1)" -ge "$LOADMAX" ]; then echo "# gate: load $(uptime | sed 's/.*load averages*: //') $(date -u +%H:%MZ)"; sleep 60; continue; fi
    if mkdir $LK 2> /dev/null; then echo "EL $(date -u +%FT%TZ) 1T bench session" > $LK/owner; return 0; fi
    echo "# gate: lock held by $(cat $LK/owner 2> /dev/null) $(date -u +%H:%MZ)"; sleep 120
  done
}
release() { rm -f $LK/owner; rmdir $LK; }
pause() { for g in ${PAUSE:-}; do kill -$1 -"$g" 2> /dev/null; done; }
trap 'pause CONT' EXIT
arms() { for b in "$@"; do for p in runs lite mix fast strong auto; do printf '%s-%s ' "$b" "$p"; done; done; }
rarms() { for b in "$@"; do for p in auto strong fast mix lite runs; do printf '%s-%s ' "$b" "$p"; done; done; }
for s in ${*:-1 2}; do
  gate > $S/gate$s.log
  pause STOP
  echo "# session $s start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" > $S/session$s.log
  case $s in
    1) THR=1 bash $H/probes-r7c/session.sh $B/rows-p4j-el-1.tsv $S/s1 $(arms p4j-r7c p4j-el p4j-r7c-aa) >> $S/session1.log 2>&1 ;;
    2) THR=1 bash $H/probes-r7c/session.sh $B/rows-p4j-el-2.tsv $S/s2 $(rarms p4j-el p4j-r7c) $(rarms p4j-r7c-aa) >> $S/session2.log 2>&1 ;;
  esac
  release
  pause CONT
  echo "# session $s end $(date -u +%FT%TZ)" >> $S/session$s.log
done
echo CHAIN-DONE >> $S/session2.log
