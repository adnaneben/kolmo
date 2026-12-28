#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): copied unchanged from claude/p4j-r9-measure 4047be5d probes-r9m/session.sh (this line added).
# CLAUDE 2026-12-27 (measure R9): copied from probes-r8m (measure R8) with names r8 -> r9, r7c -> r8, r7 -> r9-b0 (the base
# 8e55f739 rebuilt on 2026-12-27) by one perl substitution; older comments keep their history with names mapped the same way.
# CLAUDE 2026-12-26 (measure R8): copied from probes-r7m with arm names r7 -> r8, r6fix -> r8, rf -> r7 (sed); nothing else
# changed. History follows.
# CLAUDE 2026-12-25 (measure R7): copied from probes-r6m (measure R6) unchanged apart from these comments; new file, not
# Codex code. The quiet bench session of ROUND7.md section 5 step 8.
# bench.py (BENCH_REPS=3, KW_THREADS=1) driven file by file: for every panel line, one `bench.py run` with all arms in
# the given fixed order, so every arm of a file runs back to back. Session 1 uses the forward order, session 2 the
# reverse; the A/A arm (R7: p4j-r9-aa-mix = policy 9 of bench/bin/p4j-r9-aa, a byte copy of p4j-r9, from lane R7's
# bench/codecs.d/p4j-r9.json) is last in both.
# Load is logged per file.
#   session.sh ROWS TMP ARM...      (panel = bench/panel-quick.tsv + bench/panel-rest.tsv, 30 files)
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
ROWS=$1; TMP=$2; shift 2
mkdir -p "$TMP"
export BENCH_REPS=3 KW_THREADS=1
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
