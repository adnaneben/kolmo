#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): new file, not Codex code (after probes-r7c/chain.sh). Lane IL's FINAL sessions, each
# while holding bench/locks/final-session.lock (taken with mkdir; owner written; removed after; a lock older than 90
# minutes is stale and removed with a note), after the quiet-window log ends in " end ":
#   1T session 1: bench.py (probes-r7c/session.sh, BENCH_REPS=3) p4j-r7c and p4j-il, six presets each, forward order,
#                 the A/A arm p4j-r7c-aa (lite, fast) last -> bench/rows-p4j-il-1.tsv
#   1T session 2: the same in reverse order -> bench/rows-p4j-il-2.tsv
#   4T: bench/locks/IL-wants-4T created; pw_il.py forward then reverse (session4t_il.sh) -> rows-p4j-il-4t{,-2}.tsv;
#       IL-wants-4T removed.
# Load is logged per file by session.sh and per minute by session4t_il.sh. With WAIT_PROOFS=1 it first waits for
# probes-il/logs/proofs.log to say PROOFS DONE. STEPS narrows the steps (s1 s2 t4).
set -u
H=$(cd "$(dirname "$0")" && pwd)
P=$(cd "$H/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
LOCK=$B/locks/final-session.lock
S=/private/tmp/claude-501/s/022577916842/scratchpad/il/bench
mkdir -p $S
if [ "${WAIT_PROOFS:-}" = 1 ]; then until grep -q "PROOFS DONE" "$H/logs/proofs.log" 2>/dev/null; do sleep 60; done; fi
lock() { # WHAT
  while :; do
    if [ -d "$LOCK" ] && [ -n "$(find "$LOCK" -maxdepth 0 -mmin +90 2>/dev/null)" ]; then
      echo "# stale lock removed $(date -u +%FT%TZ): $(cat "$LOCK/owner" 2>/dev/null)" >> $S/locks.log; rm -rf "$LOCK"
    fi
    if tail -n 1 $V/evidence/quiet-window.log | grep -q " end " && mkdir "$LOCK" 2>/dev/null; then break; fi
    sleep 60
  done
  echo "lane IL $(date -u +%FT%TZ) $1" > "$LOCK/owner"
  echo "# lock taken $(date -u +%FT%TZ) $1" >> $S/locks.log
}
unlock() { rm -rf "$LOCK"; echo "# lock released $(date -u +%FT%TZ)" >> $S/locks.log; }
arms() { for b in "$@"; do for p in runs lite mix fast strong auto; do printf '%s-%s ' "$b" "$p"; done; done; }
rarms() { for b in "$@"; do for p in auto strong fast mix lite runs; do printf '%s-%s ' "$b" "$p"; done; done; }
for st in ${STEPS:-s1 s2 t4}; do
  case $st in
    s1) lock "bench.py session 1 THR=1 fwd"
        THR=1 bash $P/probes-r7c/session.sh $B/rows-p4j-il-1.tsv $S/s1 $(arms p4j-r7c p4j-il) p4j-r7c-aa-lite p4j-r7c-aa-fast > $S/session1.log 2>&1
        unlock ;;
    s2) lock "bench.py session 2 THR=1 rev"
        THR=1 bash $P/probes-r7c/session.sh $B/rows-p4j-il-2.tsv $S/s2 $(rarms p4j-il p4j-r7c) p4j-r7c-aa-fast p4j-r7c-aa-lite > $S/session2.log 2>&1
        unlock ;;
    t4) touch $B/locks/IL-wants-4T
        bash $H/session4t_il.sh $B/rows-p4j-il-4t.tsv fwd > $S/session4.log 2>&1
        bash $H/session4t_il.sh $B/rows-p4j-il-4t-2.tsv rev > $S/session4r.log 2>&1
        rm -f $B/locks/IL-wants-4T ;;
  esac
done
echo "CHAIN-DONE $(date -u +%FT%TZ)" >> $S/locks.log
