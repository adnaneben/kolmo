#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code. Each merged lane's headline re-measured on the integrated
# tree (ROUND7.md section 5: "a plain merge once silently lost a lane's saving"). The bench-level headlines (DW's 1T
# decode, EN's 1T encode, GT's 4T lite encode) are in the stacking tables; this script adds the lanes' own probes:
#   gt   lane GT's gtcheck (built from this tree): the guard's wall time at T = 1..16 on webster and akiyo (REPS=5)
#   (DW: its headline is the 1T decode, in the stacking table: dwbench's "base" arm compiles this tree's inverse.c,
#   which is lane DW's walk after the merge, so its step-0 A/B cannot be repeated on the integrated tree.)
#   en   lane EN's stage table (probes-en/build.sh stage_en0 = base sort.c, stage_en = this tree's), alternated
#   sh probes-r7/headlines.sh LOGDIR [gt] [en]
set -u
here=$(cd "$(dirname "$0")/.." && pwd -P); root=$(cd "$here/../../.." && pwd -P)
L=$1; shift
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus
SIX="$C/webster $C/akiyo_cif.y4m $C/../formats/weights/corpus/dev/real_devstral_vblk0.gguf $C/SRR835775.fastq $C/../formats/sqlite/corpus/dev/owid_co2.db $C/../formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf"
ld() { uptime | sed 's/.*averages*: //'; }
for j in ${*:-gt en}; do
  case $j in
    gt) sh "$here/probes-r6fix/build_probe.sh" probes-gt/gtcheck.c "$S/gtcheck"
        { echo "# gtcheck REPS=5, load $(ld)"; for f in webster akiyo_cif.y4m; do REPS=5 NAME=$f "$S/gtcheck" "$C/$f"; done
          echo "# load after $(ld)"; } > "$L/gt-headline.log" 2>&1 ;;
    en) { echo "# load $(ld)"; sh "$here/probes-en/build.sh" stage_en0 stage_en && E=$root/build/p4j/en; bash "$here/probes-en/stage_ab.sh" 4 3 "$E/stage_en0 $E/stage_en" $SIX; echo "rc=$? load after $(ld)"; } > "$L/en-headline.log" 2>&1 ;;
  esac
  echo "$j done"
done
