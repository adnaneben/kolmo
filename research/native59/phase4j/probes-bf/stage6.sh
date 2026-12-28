#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file. stage_ab.sh on lane EN's six files (32 MiB prefixes):
#   stage6.sh ROUNDS REPS "ARM ..." LOG     ARM = a binary name under build/p4j/bf/
# Refuses to run while the quiet-window log shows an official timing (last line without " end ").
set -eu
here=$(cd "$(dirname "$0")" && pwd -P)
root=$(cd "$here/../../../.." && pwd -P)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
tail -1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running: not started"; exit 9; }
B=$root/build/p4j/bf
arms=""
for a in $3; do arms="$arms $B/$a"; done
SIX="$V/formats/sqlite/corpus/dev/owid_co2.db $V/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf $V/corpus/SRR835775.fastq $V/corpus/akiyo_cif.y4m $V/corpus/webster $V/formats/weights/corpus/dev/real_devstral_vblk0.gguf"
# shellcheck disable=SC2086
bash "$here/stage_ab.sh" "$1" "$2" "$arms" $SIX > "$4" 2>&1
tail -8 "$4"
