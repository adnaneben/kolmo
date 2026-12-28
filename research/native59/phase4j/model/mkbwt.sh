#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# mkbwt.sh: block-sorted strings of the 30 development panel files, one file per block.
#
# WHAT: runs pjbwt (Codex's phase4b sorter, unmodified) over bench/panel-quick.tsv and bench/panel-rest.tsv and
#       writes OUT/NAME.b0, NAME.b1, ... plus NAME.idx (block index, length, primary row).
# WHO:  Claude, 2026-12-17, lane D. New file.
#
# Usage: sh mkbwt.sh OUTDIR [BLOCK_MIB] [check]   BLOCK_MIB 32 (default, the deliverable) or up to 127 (whole file);
#        "check" also inverts every column with b4_inverse and compares it with the input
# Needs: sh build.sh first. Memory: about 6 bytes per block byte. Skips blocks that already exist.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
bin="$here/../../../../build/p4j-model"
bench=${PJ_BENCH:-$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench}
out=$1
mib=${2:-32}
chk=${3:-}
mkdir -p "$out"
cat "$bench/panel-quick.tsv" "$bench/panel-rest.tsv" | while IFS="$(printf '\t')" read -r fam kind bytes path; do
    name=$(basename "$path")
    [ -f "$out/$name.b0" ] || nice -n 10 "$bin/pjbwt" "$path" "$out/$name" "$mib" $chk > "$out/$name.idx"
done
ls "$out" | grep -c '\.b[0-9]*$'
