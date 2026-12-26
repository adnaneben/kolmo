#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane EL): new file, not Codex code. Encoder peaks per file (plan/ROUND8.md 3.0 "memory"): lane M1's
# probes-m1/mem.py (ru_maxrss and peak footprint, maximum of REPS alternated encodes) for p4j-r7c and p4j-el on the
# 30-file panel at threads 1 and 4, policies 8 9 12 (lite, mix and auto: the only encoders whose machine code lane EL
# changed; every other function, the decoders included, compiles to p4j-r7c's instructions, probes-el/logs/
# final-fncmp-vs-r7c.txt, so their peaks are the base's). Peak memory does not depend on load; the job is stopped
# (SIGSTOP to its process group) while lane EL itself holds bench/locks/final-session.lock, so it never runs inside
# lane EL's own timing session.
#   bash probes-el/peaks_el.sh OUT.tsv LOG
set -u
H=$(cd "$(dirname "$0")/.." && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench
OUT=$1; LOG=$2
set -m
env TMP_M1=/private/tmp/claude-501/s/022577916842/scratchpad/el/mem nice -n 10 python3 -I "$H/probes-m1/mem.py" "$OUT" 3 \
    1,4 8,9,12 def "$B/bin/p4j-r7c,$B/bin/p4j-el" $(cut -f4 "$V/levels-speed-20261216/files.tsv") > "$LOG" 2>&1 &
pid=$!; st=run
while kill -0 $pid 2> /dev/null; do
  if grep -qs '^EL ' $B/locks/final-session.lock/owner; then
    if [ $st = run ]; then kill -STOP -$pid; st=stop; echo "# paused $(date -u +%H:%MZ)" >> "$LOG"; fi
  elif [ $st = stop ]; then kill -CONT -$pid; st=run; echo "# resumed $(date -u +%H:%MZ)" >> "$LOG"
  fi
  sleep 5
done
wait $pid; rc=$?
echo "rc=$rc end $(date -u +%FT%TZ)" >> "$LOG"
