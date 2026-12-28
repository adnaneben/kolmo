#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Lane BF's 4T pw.py session (probes-bf/pw_bf.py: p4j-r7c,
# p4j-bf and the A/A copy p4j-bf-aa at lite, mix and fast; three encodes and three decodes per codec, alternated
# forward / reversed / forward; median wall, max ru_maxrss and footprint) under bench/locks/final-session.lock, as
# bench_bf.sh: refuses to start while the lock is held, while any *-wants-4T file exists (RX and IL first), or during an
# official timing. PW_REVERSE=1 reverses the codec order (the second session).
#   bash probes-bf/pw_bf.sh NAME          rows: bench/pw-p4j-bf-NAME-T4.tsv; log: probes-bf/logs/pw-NAME.log
set -u
O=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
H=$(cd "$(dirname "$0")/.." && pwd -P)
LOCK=$O/bench/locks/final-session.lock
NAME=$1
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || exit 2
ls "$O"/bench/locks/*-wants-4T >/dev/null 2>&1 && exit 2
mkdir "$LOCK" 2>/dev/null || exit 2
echo "lane BF $(date -u +%FT%TZ) pw.py 4T session $NAME" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT
{
  echo "# lane BF pw 4T $NAME start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') PW_REVERSE=${PW_REVERSE:-0}"
  python3 "$H/probes-bf/pw_bf.py" 4 "$O/bench/pw-p4j-bf-$NAME-T4.tsv" "/private/tmp/claude-501/s/022577916842/scratchpad/bf/pw-$NAME"
  echo "# rc=$? end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
} > "$H/probes-bf/logs/pw-$NAME.log" 2>&1
