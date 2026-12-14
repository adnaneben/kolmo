#!/bin/sh
# Sizes only, one thread per tool: one row per (file, tool) as "split<TAB>file<TAB>bytes<TAB>tool<TAB>size".
# usage: sizes.sh <kolmo binary> <label> <corpus dir> <rows file> [levels]   (levels default: "3 5 9 U")
# A kolmo row is written only after the frame decodes to the same bytes (cmp). Leaders: KOLMO_LEADERS=1 adds
# xz -9e and zstd -19 (both -T1).
set -u
K=$1; L=$2; C=$3; OUT=$4; LV=${5:-"3 5 9 U"}
T=$(mktemp -d "${TMPDIR:-/tmp}/colsz.XXXXXX"); trap 'rm -rf "$T"' EXIT
for split in dev holdout; do
  for f in "$C/$split"/*; do
    b=$(basename "$f"); n=$(wc -c < "$f" | tr -d ' ')
    for lv in $LV; do
      nice -n 15 "$K" -"$lv" -T1 -c "$f" > "$T/z" || { echo "FAIL enc $b $lv" >&2; continue; }
      nice -n 15 "$K" -d -T1 -c "$T/z" > "$T/d" && cmp -s "$T/d" "$f" || { echo "FAIL rt $b $lv" >&2; continue; }
      printf '%s\t%s\t%s\t%s\t%s\n' "$split" "$b" "$n" "$L-$lv" "$(wc -c < "$T/z" | tr -d ' ')" >> "$OUT"
    done
    if [ "${KOLMO_LEADERS:-0}" = 1 ]; then
      printf '%s\t%s\t%s\t%s\t%s\n' "$split" "$b" "$n" "xz-9e" "$(nice -n 15 xz -9e -T1 -c < "$f" | wc -c | tr -d ' ')" >> "$OUT"
      printf '%s\t%s\t%s\t%s\t%s\n' "$split" "$b" "$n" "zstd-19" "$(nice -n 15 zstd -19 -T1 -c -q < "$f" | wc -c | tr -d ' ')" >> "$OUT"
    fi
  done
done
