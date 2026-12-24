#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): quick development A/B of the decoder (not a bench.py claim): every panel file of at
# least MIN bytes is encoded by the base binary with POLICY, then decoded REPS times by OLD and NEW alternately (order
# flipped every rep) at one thread; one line per decode: file, binary, instructions retired, cycles, peak footprint.
#   sh ab.sh OLD NEW POLICY LOG [REPS] [MIN]
set -u
OLD=$1; NEW=$2; POL=$3; LOG=$4; REPS=${5:-3}; MIN=${6:-2000000}
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
BASE=$V/native-perf-20261217/bench/bin/p4j-r6p0
S=/private/tmp/claude-501/s/022577916842/scratchpad/d1/ab$$
mkdir -p $S
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') pol $POL" >> "$LOG"
while IFS="$(printf '\t')" read fam kind bytes path; do
  [ "$bytes" -ge "$MIN" ] || continue
  f=$(basename "$path")
  KW_THREADS=1 KW_POLICY=$POL $BASE c "$path" $S/x.p >/dev/null 2>&1 || continue
  r=1
  while [ $r -le $REPS ]; do
    if [ $((r % 2)) = 1 ]; then pair="$OLD $NEW"; else pair="$NEW $OLD"; fi
    for bin in $pair; do
      /usr/bin/time -l env KW_THREADS=1 $bin d $S/x.p $S/x.d 2> $S/tm >/dev/null
      cmp -s "$path" $S/x.d && ok=ok || ok=BAD
      echo "$f $POL $(basename $bin) $(grep -E 'instructions retired' $S/tm | awk '{print $1}') $(grep -E 'cycles elapsed' $S/tm | awk '{print $1}') $(grep -E 'peak memory footprint' $S/tm | awk '{print $1}') $ok" >> "$LOG"
    done
    r=$((r+1))
  done
done < $V/levels-speed-20261216/files.tsv
rm -rf $S
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
