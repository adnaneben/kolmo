#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane GT): new file, a probe. Ring variants (scratch copies of copy.h with one knob changed) on
# lane R6FIX's ringcount probe (the copy prefilter's first step with the ring and H helpers on one file): instructions
# retired (median of REPS, default 3) and the ring's event counts. Variants:
#   base    copy.h as is
#   spinN   PRE_SPIN = N (128 now)
#   setN    lazy set when output grows by less than 1/N of the positions (N = 8 now)
#   clrN    lazy cleared when output grows by more than 1/N of them (N = 2 now)
#   aheadN  PRE_AHEAD = N (16 now)
#   s2c34   lazy set below 1/2, cleared above 3/4
#   sh ringvar.sh OUTDIR H "VARIANT..." FILE...
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
out=$1; H=$2; vars=$3; shift 3
REPS=${REPS:-3}
mkdir -p "$out"
for v in $vars; do
    d=$out/$v; mkdir -p "$d"; cp "$here/copy.h" "$d/copy.h"
    case $v in
        base) ;;
        spin*) n=${v#spin}; sed -i '' "s/PRE_SPIN=128/PRE_SPIN=$n/" "$d/copy.h" ;;
        set*) n=${v#set}; sed -i '' "s/(uint64_t)(used-lu)\*8<(uint64_t)(i-li)/(uint64_t)(used-lu)*$n<(uint64_t)(i-li)/" "$d/copy.h" ;;
        clr*) n=${v#clr}; sed -i '' "s/lazy?(uint64_t)(used-lu)\*2<=(uint64_t)(i-li)/lazy?(uint64_t)(used-lu)*$n<=(uint64_t)(i-li)/" "$d/copy.h" ;;
        s2c34) sed -i '' "s/lazy?(uint64_t)(used-lu)\*2<=(uint64_t)(i-li):(uint64_t)(used-lu)\*8<(uint64_t)(i-li)/lazy?(uint64_t)(used-lu)*4<=3*(uint64_t)(i-li):(uint64_t)(used-lu)*2<(uint64_t)(i-li)/" "$d/copy.h" ;;
        ahead*) n=${v#ahead}; sed -i '' "s/PRE_AHEAD=16,/PRE_AHEAD=$n,/" "$d/copy.h" ;;
    esac
    cmp -s "$here/copy.h" "$d/copy.h" && [ "$v" != base ] && { echo "variant $v did not apply"; exit 1; }
    cc -O2 -std=c11 -DP4J_RING_COUNT -I"$d" -I"$here" -I"$root/src" "$here/probes-r6fix/ringcount.c" -lpthread -o "$d/ringcount" 2>/dev/null
done
for f in "$@"; do
    for v in $vars; do
        r=0; : > "$out/$v/i"
        while [ $r -lt "$REPS" ]; do
            /usr/bin/time -l "$out/$v/ringcount" "$f" "$H" > "$out/$v/o" 2> "$out/$v/e"
            awk '/instructions retired/{print $1}' "$out/$v/e" >> "$out/$v/i"; r=$((r+1))
        done
        printf "%s\t%s\t%s\t%s\n" "$(basename "$f")" "$v" "$(sort -n "$out/$v/i" | awk '{a[NR]=$1} END {print a[int((NR+1)/2)]}')" "$(cut -d'|' -f2 "$out/$v/o")"
    done
done
