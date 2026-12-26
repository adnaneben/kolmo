#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): step 0 (ii) of lane HW: lane D1's stage split (probes-d1/stage0.sh: model / build passes /
# walk per decode, one thread) re-run at p4j-r8 on the column-path files named by ROUND9.md lane HW. Differences from
# stage0.sh: the encoder is the given BASE binary (p4j-r8); only files whose files.tsv line matches PATTERN are taken.
#   sh stage0_hw.sh PROF_BIN BASE_BIN LOG PATTERN [POLICIES] [REPS]
set -u
PROF=$1; BASE=$2; LOG=$3; PAT=$4; POLS=${5:-"10"}; REPS=${6:-3}
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
S=/private/tmp/claude-501/s/022577916842/scratchpad/hw/s0
mkdir -p $S
: > "$LOG"
echo "start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')" >> "$LOG"
grep -E "$PAT" $V/levels-speed-20261216/files.tsv | while IFS="$(printf '\t')" read fam kind bytes path; do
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
