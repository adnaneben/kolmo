#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code. A quick development check of the peaks (the method of
# verify-r10-review/tlspeak.sh, with the binaries as arguments): ru_maxrss of decode and encode at KW_THREADS=T
# (default 1), default policy (mix) or KW_POLICY, the binaries alternated, RUNS rounds per file. Every decode is checked
# with cmp. Rows: file bin run dec enc load1. Development rows only (no lock; load printed), not timing evidence.
#   sh quickpk.sh OUT.tsv RUNS "BIN..." FILE...
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
out=$1; runs=$2; bins=$3; shift 3
tmp=${TMPDIR:-/tmp}/m1qpk.$$; mkdir -p "$tmp"
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running" >&2; exit 3; }
export KW_THREADS=${KW_THREADS:-1}
for f in "$@"; do
  n=$(basename "$f")
  set -- $bins
  "$1" c "$f" "$tmp/z" || exit 1
  for r in $(seq 1 "$runs"); do
    for b in $bins; do
      d=$( { /usr/bin/time -l "$b" d "$tmp/z" "$tmp/o"; } 2>&1 | awk '/maximum resident/ {print $1}')
      cmp -s "$f" "$tmp/o" || echo "ROUNDTRIP FAIL $b $n"
      e=$( { /usr/bin/time -l "$b" c "$f" "$tmp/z2"; } 2>&1 | awk '/maximum resident/ {print $1}')
      cmp -s "$tmp/z" "$tmp/z2" || echo "KWB DIFFERS $b $n"
      printf '%s\t%s\t%d\t%d\t%d\t%s\n' "$n" "$b" "$r" "$d" "$e" "$(sysctl -n vm.loadavg | awk '{print $2}')" >> "$out"
    done
  done
done
rm -rf "$tmp"
