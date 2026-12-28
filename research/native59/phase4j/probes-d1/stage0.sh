#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): step 0 of lane D1: the decoder's stages per file at one thread (prof binary from
# build.sh prof). Every panel file is encoded by the base binary (p4j-r6p0) with each policy given, then decoded REPS
# times by the prof binary; every D1 line of each decode goes to the log with the file and policy.
#   sh stage0.sh PROF_BIN LOG [POLICIES] [REPS]
set -u
PROF=$1; LOG=$2; POLS=${3:-"8 10"}; REPS=${4:-3}
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
BASE=$V/native-perf-20261217/bench/bin/p4j-r6p0
S=/private/tmp/claude-501/s/022577916842/scratchpad/d1/s0
mkdir -p $S
: > "$LOG"
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
tail -n +1 $V/levels-speed-20261216/files.tsv | while IFS="$(printf '\t')" read fam kind bytes path; do
  f=$(basename "$path")
  for pol in $POLS; do
    KW_THREADS=1 KW_POLICY=$pol $BASE c "$path" $S/x.p >/dev/null 2>&1 || { echo "ENCFAIL $f $pol" >> "$LOG"; continue; }
    r=1
    while [ $r -le $REPS ]; do
      KW_THREADS=1 $PROF d $S/x.p $S/x.d 2> $S/err >/dev/null
      cmp -s "$path" $S/x.d || echo "DECFAIL $f $pol" >> "$LOG"
      sed "s|^|$f $pol $r |" $S/err >> "$LOG"
      r=$((r+1))
    done
  done
done
rm -f $S/x.p $S/x.d
echo "end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
