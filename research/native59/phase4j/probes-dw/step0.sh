#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DW): step 0 runs: each dwbench binary named on the command line on the gate's columns
# (webster's 41.5 MB compact column = fast's; webster's first half 20.7 MB in mode 4 = lite's first block; fastq 17.4 MB
# in mode 4 = fast's fused column; owid_co2.db first 16.0 MB in mode 0), REPS pairs each, load before and after each run.
#   sh step0.sh LOG REPS BIN...
set -u
LOG=$1; REPS=$2; shift 2
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
W=$V/corpus/webster
FQ=$V/corpus/SRR835775.fastq
DB=$V/formats/sqlite/corpus/dev/owid_co2.db
OO=$V/corpus/ooffice
EX=$V/impact/corpus/dev/exe__ooffice-x86
AG=$V/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf
S=/private/tmp/claude-501/s/022577916842/scratchpad/dw
# SET=wide (CLAUDE 2026-12-25, lane DW): smaller mode-0 columns and lane SF's slow periodic columns (7 i mod 256,
# i < P, repeated, 24 MiB; generated in the scratchpad) instead of the gate's four
if [ "${SET:-gate}" = wide ]; then COLS="$OO|0|0 $EX|0|0 $AG|0|0 $S/pmod128_24M|0|0 $S/pmod64_24M|0|0"
else COLS="$W|0|0 $W|0|20729352 $FQ|0|17375849 $DB|0|15959653"; fi
for b in "$@"; do
  for c in $COLS; do
    c=$(echo "$c" | tr '|' ' ')
    set -- $c
    echo "load $(sysctl -n vm.loadavg) $(date -u +%TZ) $(basename $b)" >> "$LOG"
    nice -n 10 "$b" "$1" "$2" "$3" 1 "$REPS" >> "$LOG" 2>&1 || echo "FAIL $b $c" >> "$LOG"
  done
done
echo "end $(sysctl -n vm.loadavg) $(date -u +%TZ)" >> "$LOG"
