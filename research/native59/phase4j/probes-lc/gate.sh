#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LC): new file, not Codex code. Lane LC's step-0 gate inside the encoder: probes-el/elab.py
# (elcyc, the PJM model encoder alone, 33 block-sorted strings, ROUNDS x REPS, arm order rotated and reversed every
# other round, A/A arm) per preset. Waits while an official timing runs (quiet-window log) or a final bench session
# asks for quiet (bench/locks/quiet-request); logs load1.
#   bash probes-lc/gate.sh OUT "lite mix fast" name=bin ...      (ROUNDS, REPS from the environment; default 5, 3)
set -u
H=$(cd "$(dirname "$0")" && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
LOCKS=$V/native-perf-20261217/bench/locks
BWT=${BWT:-/private/tmp/claude-501/s/022577916842/scratchpad/lc/bwt}
OUT=$1; PRESETS=$2; shift 2
mkdir -p "$OUT"
for p in $PRESETS; do
  while :; do
    if ! tail -1 $V/evidence/quiet-window.log | grep -q ' end '; then echo "# wait: official timing $(date -u +%H:%MZ)"; sleep 120; continue; fi
    # a development measurement needs no lock (ROUND10.md 3.0), but a final session's quiet request is honoured
    if [ -e "$LOCKS/quiet-request" ]; then echo "# wait: quiet-request ($(cat $LOCKS/quiet-request 2>/dev/null)) $(date -u +%H:%MZ)"; sleep 120; continue; fi
    break
  done
  echo "# $p start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
  python3 "$H/../probes-el/elab.py" "$OUT/ab-$p.tsv" "$p" ${ROUNDS:-5} ${REPS:-3} "$@" -- "$BWT"/*.b[0-9] > "$OUT/ab-$p.log" 2>&1
  tail -n 14 "$OUT/ab-$p.log"
  echo "# $p end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
done
