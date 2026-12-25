#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code. Lane EN's sorter proofs on the integrated tree (ROUND7.md
# section 5 step 6: "EN: vab at 1-16 threads"), as probes-e1/vabproofs.sh but with lane EN's builds (probes-en/build.sh:
# lane V's probes-v/vab.c, this tree's sort.c against p4j-r6fix's b56dd3a4 sorter):
#   names   EN_CHECK build (every "new class" bit against the old test, abort on a difference), 30 panel files, 1T
#   check   suffix arrays, column and rows against the base sorter, 30 panel files, T = 1 2 3 4 8 16
#   tiny    the 4 MiB SB_CAP build at T = 2 3 4 8 16 on lane V's six files
#   tsan    the tiny build under ThreadSanitizer at T = 4 on the six files
#   asan    the tiny build under ASan+UBSan at T = 1 and 4 on the six files
#   sh probes-r7/vab_r7.sh LOGDIR [STEP...]
set -u
here=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$here/../../.." && pwd -P)
L=$1; shift; mkdir -p "$L"
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
PANEL=$(cat "$here/probes-e1/panel.txt")
SIX="$C/corpus/webster $C/corpus/akiyo_cif.y4m $C/formats/weights/corpus/dev/real_devstral_vblk0.gguf $C/corpus/SRR835775.fastq
$C/formats/sqlite/corpus/dev/owid_co2.db $C/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf"
B=$root/build/p4j/en
rc=0
for s in ${*:-names check tiny tsan asan}; do
  case $s in
    names) SA_FLAGS=-DEN_CHECK sh "$here/probes-en/build.sh" vab && mv "$B/vab" "$B/vab_enc" || exit 1
       nice -n 10 "$B/vab_enc" check 1 $PANEL > "$L/vab_names.log" 2>&1; r=$?; tail -n 1 "$L/vab_names.log"; echo "rc=$r" >> "$L/vab_names.log" ;;
    # CLAUDE 2026-12-25 (lane R7C): check, tiny and asan record vab's own exit status (was `| tail`, whose status `rc=$?`
    # recorded, and r=0 after the loop; lanes/R7-verify-review.md F7): the output goes to a file first, tail reads it
    check) sh "$here/probes-en/build.sh" vab || exit 1
       r=0
       for t in 1 2 3 4 8 16; do echo "T=$t"; nice -n 10 "$B/vab" check $t $PANEL > "$B/vab.out" 2>&1; rt=$?
           tail -n 1 "$B/vab.out"; echo "rc=$rt"; [ $rt = 0 ] || r=1; done > "$L/vab_check.log" 2>&1 ;;
    tiny) sh "$here/probes-en/build.sh" vab_tiny || exit 1
       r=0
       for t in 2 3 4 8 16; do echo "tiny T=$t"; SB_CAP=4194304 nice -n 10 "$B/vab_tiny" check $t $SIX > "$B/vab.out" 2>&1; rt=$?
           tail -n 1 "$B/vab.out"; echo "rc=$rt"; [ $rt = 0 ] || r=1; done > "$L/vab_tiny.log" 2>&1 ;;
    tsan) sh "$here/probes-en/build.sh" vab_tsan || exit 1
       SB_CAP=4194304 nice -n 10 "$B/vab_tsan" check 4 $SIX > "$L/vab_tsan4.log" 2>&1; r=$?; echo "rc=$r" >> "$L/vab_tsan4.log" ;;
    asan) sh "$here/probes-en/build.sh" vab_asan || exit 1
       r=0
       for t in 1 4; do echo "asan T=$t"; SB_CAP=4194304 nice -n 10 "$B/vab_asan" check $t $SIX > "$B/vab.out" 2>&1; rt=$?
           tail -n 3 "$B/vab.out"; echo "rc=$rt"; [ $rt = 0 ] || r=1; done > "$L/vab_asan.log" 2>&1 ;;
  esac
  [ $r = 0 ] || rc=1
  echo "$s done rc=$r"
done
grep -h "VAB PASS\|DIFFERENT\|FAIL\|ThreadSanitizer\|ERROR" "$L"/vab_*.log | sort | uniq -c
exit $rc
