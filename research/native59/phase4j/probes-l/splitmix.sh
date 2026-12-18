#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md).
# lane L: does j_enc_split() lose on mixed inputs? Prefixes of big/cat (webster 41.5 MB, then akiyo, devstral,
# feather) of 40..64 MiB, policy 9: lane L encoder (split rule) against a scratch copy without the rule.
W=${W:-$(cd "$(dirname "$0")/../../../.." && pwd)}  # repository root
H=$W/research/native59/phase4j
d=$W/build/l/sm; mkdir -p $d
sed -e 's/if(count!=1 || n<=J_BIG) return count;/return count;/' $H/frame.c > $d/frame.c
cp $H/*.h $d/
WRAP=${REVIEW:?set REVIEW to the review folder}/native-perf-20261217/bench/wrappers
cc -O3 -mcpu=native -ffp-contract=off -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I$WRAP -I$d -I$H -I$W/src $H/cli.c $d/frame.c $H/sort.c $H/inverse.c $H/model/pjm.c $W/src/algo/krans.c $W/src/algo/par.c -lpthread -o $d/nosplit || exit 1
for mb in ${SIZES:-40 44 48 56 64}; do
  head -c $((mb*1048576)) $W/build/l/big/cat > $d/in
  KW_POLICY=9 ${BIN:-$W/build/p4j/p4j-l} c $d/in $d/a || exit 1
  KW_POLICY=9 $d/nosplit c $d/in $d/b || exit 1
  a=$(stat -f %z $d/a); b=$(stat -f %z $d/b)
  echo "$mb MiB: rule $a ($(python3 $W/build/l/frames.py --parse $d/a | awk '{print $4}')) one-block $b  $(python3 -c "print('%+.3f%%' % (100*($a/$b-1)))")"
done
rm -rf $d
