#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Lane E1's sorter proofs, as lane V's (lanes/V.md section 4)
# but against the base sorter of claude/p4j-r6p0 (probes-e1/build.sh): vab check on the 30 panel files (64 MiB cap,
# plus slices and the generated kinds) at 1, 2, 3, 4, 8 and 16 threads; vab_e1_tiny on lane V's six files at a 4 MiB
# cap at 2, 3, 4, 8 and 16 threads; vab_e1_tsan at 4 threads to the end; vab_e1_asan at 1 and 4 threads. One log per
# check in LOGDIR (default probes-e1/logs). STEPS narrows (default "check tiny tsan asan").
#   sh probes-e1/vabproofs.sh [LOGDIR]
set -u
here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$here/../../.." && pwd -P)
L=${1:-$here/probes-e1/logs}
mkdir -p "$L"
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
PANEL=$(cat "$here/probes-e1/panel.txt")
SIX="$C/corpus/webster $C/corpus/akiyo_cif.y4m $C/formats/weights/corpus/dev/real_devstral_vblk0.gguf $C/corpus/SRR835775.fastq
$C/formats/sqlite/corpus/dev/owid_co2.db $C/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf"
B=$root/build/p4j
for s in ${STEPS:-check tiny tsan asan}; do
  case $s in
    check) sh "$here/probes-e1/build.sh" vab_e1 || exit 1
       for t in 1 2 3 4 8 16; do echo "T=$t"; nice -n 10 "$B/vab_e1" check $t $PANEL | tail -n 1; done > "$L/vab_check_panel.log" 2>&1 ;;
    tiny) sh "$here/probes-e1/build.sh" vab_e1_tiny || exit 1
       for t in 2 3 4 8 16; do echo "tiny T=$t"; SB_CAP=4194304 nice -n 10 "$B/vab_e1_tiny" check $t $SIX | tail -n 1; done > "$L/vab_tiny.log" 2>&1 ;;
    tsan) sh "$here/probes-e1/build.sh" vab_e1_tsan || exit 1
       SB_CAP=4194304 nice -n 10 "$B/vab_e1_tsan" check 4 $SIX > "$L/vab_tsan4.log" 2>&1; echo "rc=$?" >> "$L/vab_tsan4.log" ;;
    asan) sh "$here/probes-e1/build.sh" vab_e1_asan || exit 1
       for t in 1 4; do echo "asan T=$t"; SB_CAP=4194304 nice -n 10 "$B/vab_e1_asan" check $t $SIX 2>&1 | tail -n 3; done > "$L/vab_asan.log" 2>&1 ;;
  esac
  echo "$s done"
done
