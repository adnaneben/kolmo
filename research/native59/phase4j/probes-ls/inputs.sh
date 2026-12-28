#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Makes lane LS's sorter-ledger inputs in $1 (scratch; delete after
# use): prefixes of 4, 8, 12, 16, 20, 25, 32 and 41.5 MiB of seven panel files (only cuts below the file's size) and each
# file whole; webster's and four held-out > 32 MiB texts' two halves (frame.c's equal split: the first ceil(n/2) bytes,
# then the rest) and 32 MiB prefixes. Prints the lists: sizes.txt (prefix ladder), split.txt (whole, halves, 32 MiB).
set -eu
D=$1; mkdir -p "$D"
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
S=/private/tmp/claude-501/s/022577916842/scratchpad
FILES="webster:$C/corpus/webster akiyo:$C/corpus/akiyo_cif.y4m devstral:$C/formats/weights/corpus/dev/real_devstral_vblk0.gguf
fastq:$C/corpus/SRR835775.fastq owiddb:$C/formats/sqlite/corpus/dev/owid_co2.db
applegothic:$C/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf
feather:$C/formats/columnar/corpus/dev/owid_co2.uncompressed.feather"
: > "$D/sizes.txt"
for fp in $FILES; do
  nm=${fp%%:*}; f=${fp#*:}; sz=$(stat -f %z "$f")
  for cut in 4 8 12 16 20 25 32 41.5; do
    b=$(python3 -c "print(int($cut*1048576))")
    [ "$b" -lt "$sz" ] || continue
    [ -e "$D/${nm}_p${cut}" ] || head -c "$b" "$f" > "$D/${nm}_p${cut}"
    echo "$D/${nm}_p${cut}" >> "$D/sizes.txt"
  done
  [ -e "$D/${nm}_whole" ] || cp "$f" "$D/${nm}_whole"
  echo "$D/${nm}_whole" >> "$D/sizes.txt"
done
: > "$D/split.txt"
for fp in "webster:$C/corpus/webster" "pfbtext:$S/vrf/my/pf_b_text_40M" "pfctext:$S/vrf/my/pf_c_text_56M" \
          "bin8text:$S/vrf/my/bin8_text_44M" "wordmaplog:$S/r6fixv/x/wordmap_log_56M"; do
  nm=${fp%%:*}; f=${fp#*:}; sz=$(stat -f %z "$f"); h=$(( (sz+1)/2 ))
  [ -e "$D/${nm}_whole" ] || cp "$f" "$D/${nm}_whole"
  [ -e "$D/${nm}_h1" ] || head -c "$h" "$f" > "$D/${nm}_h1"
  [ -e "$D/${nm}_h2" ] || tail -c "$((sz-h))" "$f" > "$D/${nm}_h2"
  [ -e "$D/${nm}_p32" ] || head -c 33554432 "$f" > "$D/${nm}_p32"
  printf '%s\n' "$D/${nm}_whole" "$D/${nm}_h1" "$D/${nm}_h2" "$D/${nm}_p32" >> "$D/split.txt"
done
wc -l "$D/sizes.txt" "$D/split.txt"; du -sh "$D"
