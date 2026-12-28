#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Lane BF's FINAL bench.py sessions (ROUND8.md 3.0: BENCH_REPS=3,
# arms alternated, both orders, A/A arm, load reported), through probes-r7c/session.sh (bench.py file by file, every arm
# of a file back to back). Takes bench/locks/final-session.lock (mkdir, owner "lane BF <UTC time>"), refuses to start
# while it is held by another lane (a lock older than 90 minutes is reported, not removed: the operator decides), and
# for a 4T session refuses while any *-wants-4T file exists. Releases the lock on exit.
#   bash probes-bf/bench_bf.sh SESSION THR ORDER PRESETS...
#     ORDER  fwd: per preset p4j-r7c-P, p4j-bf-P, p4j-bf-aa-P;  rev: p4j-bf-aa-P, p4j-bf-P, p4j-r7c-P
#   rows: bench/rows-p4j-bf-SESSION.tsv; log: probes-bf/logs/bench-SESSION.log (sessions ses1, ses2, ...)
set -u
O=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
H=$(cd "$(dirname "$0")/.." && pwd -P)
LOCK=$O/bench/locks/final-session.lock
SES=$1; THR=$2; ORD=$3; shift 3
LOG=$H/probes-bf/logs/bench-$SES.log
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running: not started" >&2; exit 2; }
if [ "$THR" != 1 ] && ls "$O"/bench/locks/*-wants-4T >/dev/null 2>&1; then echo "a lane wants 4T: not started" >&2; exit 2; fi
if ! mkdir "$LOCK" 2>/dev/null; then
  echo "lock held: $(cat "$LOCK/owner" 2>/dev/null); age $(( $(date +%s) - $(stat -f %m "$LOCK") )) s" >&2; exit 2
fi
echo "lane BF $(date -u +%FT%TZ) session $SES THR=$THR $ORD" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT
arms=()
for p in "$@"; do
  case $ORD in
    fwd) arms+=("p4j-r7c-$p" "p4j-bf-$p" "p4j-bf-aa-$p") ;;
    rev) arms+=("p4j-bf-aa-$p" "p4j-bf-$p" "p4j-r7c-$p") ;;
  esac
done
{
  echo "# lane BF session $SES THR=$THR order $ORD start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
  echo "# arms: ${arms[*]}"
  echo "# sha256: $(shasum -a 256 "$O/bench/bin/p4j-r7c" "$O/bench/bin/p4j-bf" "$O/bench/bin/p4j-bf-aa" | awk '{print substr($1,1,16)}' | tr '\n' ' ')"
  THR=$THR bash "$H/probes-r7c/session.sh" "$O/bench/rows-p4j-bf-$SES.tsv" "/private/tmp/claude-501/s/022577916842/scratchpad/bf/ses-$SES" "${arms[@]}"
  echo "# lane BF session $SES end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
} > "$LOG" 2>&1
