#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Lane K's sa_par and sa_par_tiny (probes-k/build.sh) on this
# tree's sort.c, as lane V ran them (lanes/V.md section 4): lane V's six files, 32 MiB cap (sa_par) and 4 MiB cap
# (sa_par_tiny), threads 2, 3, 4, 8 and 16. Log to $1.
here=$(cd "$(dirname "$0")/.." && pwd -P); root=$(cd "$here/../../.." && pwd -P)
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
SIX="$C/corpus/webster $C/corpus/akiyo_cif.y4m $C/formats/weights/corpus/dev/real_devstral_vblk0.gguf $C/corpus/SRR835775.fastq $C/formats/sqlite/corpus/dev/owid_co2.db $C/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf"
sh "$here/probes-k/build.sh" sa_par sa_par_tiny || exit 1
for t in 2 3 4 8 16; do echo "sa_par T=$t: $(SB_CAP=33554432 nice -n 10 "$root/build/p4j/sa_par" check $t $SIX | tail -n 1)"; done > "$1" 2>&1
for t in 2 3 4 8 16; do echo "sa_par_tiny T=$t: $(SB_CAP=4194304 nice -n 10 "$root/build/p4j/sa_par_tiny" check $t $SIX | tail -n 1)"; done >> "$1" 2>&1
