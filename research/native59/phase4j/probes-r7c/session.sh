#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): copy of probes-r7m/session.sh (measure R7); new file, not Codex code. One change: the
# thread count is THR (default 1; was fixed at KW_THREADS=1). bench.py (BENCH_REPS=3) driven file by file: for every
# panel line one `bench.py run` with all arms in the given order, so every arm of a file runs back to back. Load is
# logged per file.
#   THR=1 session.sh ROWS TMP ARM...      (panel = bench/panel-quick.tsv + bench/panel-rest.tsv, 30 files)
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
ROWS=$1; TMP=$2; shift 2
mkdir -p "$TMP"
export BENCH_REPS=3 KW_THREADS=${THR:-1}
k=0
grep -hv '^#' "$B/panel-quick.tsv" "$B/panel-rest.tsv" > "$TMP/panel.tsv"
while IFS= read -r line; do
  [ -n "$line" ] || continue
  k=$((k+1))
  printf '%s\n' "$line" > "$TMP/one.tsv"
  echo "# file $k $(date -u +%H:%M:%SZ) $(uptime | sed 's/.*load averages*: //')"
  python3 "$B/bench.py" run "$TMP/one.tsv" "$ROWS" "$@" < /dev/null
done < "$TMP/panel.tsv"
echo "# end $(date -u +%H:%M:%SZ) $(uptime | sed 's/.*load averages*: //')"
rm -f "$TMP/one.tsv" "$TMP/panel.tsv"
