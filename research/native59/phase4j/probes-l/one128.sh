#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md).
# lane L: finding 2 check. A scratch copy of frame.c with J_ONE = 1<<27 (test only, not in the repo) writes one block
# for a 65 MiB input; the lane L decoder (build/p4j/p4j-l) must refuse that frame; the round-2 decoder accepted it.
W=${W:-$(cd "$(dirname "$0")/../../../.." && pwd)}  # repository root
H=$W/research/native59/phase4j
d=$W/build/l/one; mkdir -p $d
sed -e 's/J_ROWS16=1<<24, J_ONE=1<<26 }/J_ROWS16=1<<24, J_ONE=1<<27 }/' -e 's/if(count!=1 || n<=J_BIG) return count;/return count;/' $H/frame.c > $d/frame.c
grep -q 'J_ONE=1<<27' $d/frame.c || { echo sed failed; exit 1; }
cp $H/*.h $d/ 2>/dev/null
WRAP=${REVIEW:?set REVIEW to the review folder}/native-perf-20261217/bench/wrappers
cc -O2 -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I$WRAP -I$d -I$H -I$W/src $H/cli.c $d/frame.c $H/sort.c $H/inverse.c $H/model/pjm.c $W/src/algo/krans.c $W/src/algo/par.c -lpthread -o $d/p4j-one || exit 1
head -c $((65*1048576)) $W/build/l/big/cat > $d/in
for p in 7 9; do
  KW_POLICY=$p $d/p4j-one c $d/in $d/f$p || exit 1
  python3 $W/build/l/frames.py --parse $d/f$p
  $d/p4j-one d $d/f$p $d/o && cmp -s $d/o $d/in && echo "p$p scratch decoder (J_ONE=128 MiB): accepted"
  if $W/build/p4j/p4j-l d $d/f$p $d/o 2>$d/err; then echo "p$p lane L decoder: ACCEPTED (wrong)"; else echo "p$p lane L decoder: refused ($(head -c 120 $d/err))"; fi
  if ${REVIEW:?set REVIEW to the review folder}/native-perf-20261217/bench/bin/p4j-r2 d $d/f$p $d/o 2>/dev/null && cmp -s $d/o $d/in; then echo "p$p round-2 decoder: accepted"; else echo "p$p round-2 decoder: refused"; fi
done
rm -rf $d
