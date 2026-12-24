#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane V): new file, not Codex code. bench.py with the arms alternated FILE by FILE (bench.py run
# itself is codec-major: every file of one codec, then the next codec), so that old and new see the same load:
# for every panel line, a one-line panel in TMP and one `bench.py run` with the arms in order, reversed on every
# other file. Rows are appended to ROWS (bench.py resumes). Set BENCH_REPS as for bench.py.
#   bench_alt.sh BENCH_DIR ROWS TMP ARM... < PANEL.tsv lines (cat panel-quick.tsv panel-rest.tsv | bench_alt.sh ...)
set -u
B=$1; ROWS=$2; TMP=$3; shift 3
mkdir -p "$TMP"
k=0
while IFS= read -r line; do
  [ -n "$line" ] || continue
  k=$((k+1))
  printf '%s\n' "$line" > "$TMP/one.tsv"
  arms=("$@")
  if [ $((k % 2)) -eq 0 ]; then
    rev=(); for ((i=${#arms[@]}-1;i>=0;i--)); do rev+=("${arms[i]}"); done; arms=("${rev[@]}")
  fi
  echo "# file $k $(uptime | sed 's/.*load averages*: //')" >&2
  python3 "$B/bench.py" run "$TMP/one.tsv" "$ROWS" "${arms[@]}" >&2 < /dev/null
done
rm -f "$TMP/one.tsv"
