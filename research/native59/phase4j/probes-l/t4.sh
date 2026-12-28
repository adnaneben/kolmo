#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md).
# lane L: 4-thread wall time, /usr/bin/time, three runs each, old (p4j-r2) and new (p4j-l) alternated, encode and
# decode; inputs: the 128 MiB test input (big/m128), akiyo, webster, devstral; policies 9 (mix) and 12 (auto).
# Prints: input policy binary op run wall_s peak_MiB
here=$(cd "$(dirname "$0")" && pwd)
BIN=${REVIEW:?set REVIEW to the review folder}/native-perf-20261217/bench/bin
tmp=$here/t4tmp; mkdir -p $tmp
for in in "$@"; do
  for p in 9 12; do
    for r in 1 2 3; do
      for b in p4j-r2 p4j-l; do
        KW_POLICY=$p KW_THREADS=4 /usr/bin/time -l $BIN/$b c $in $tmp/f.$b 2> $tmp/t || exit 1
        echo "$(basename $in) p$p $b enc $r $(awk '/ real /{print $1}' $tmp/t) $(awk '/peak memory footprint/{printf "%.1f", $1/1048576}' $tmp/t)"
        KW_THREADS=4 /usr/bin/time -l $BIN/$b d $tmp/f.$b $tmp/o 2> $tmp/t || exit 1
        cmp -s $tmp/o $in || { echo MISMATCH; exit 1; }
        echo "$(basename $in) p$p $b dec $r $(awk '/ real /{print $1}' $tmp/t) $(awk '/peak memory footprint/{printf "%.1f", $1/1048576}' $tmp/t)"
      done
    done
  done
done
rm -rf $tmp
