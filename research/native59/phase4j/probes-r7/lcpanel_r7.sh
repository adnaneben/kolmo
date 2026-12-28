#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): copy of probes-dw/lcpanel.sh with the scratch folder r7/ (test only); the base tree
# r7/basetree is made by probes-r7/proofs_r7.sh (git archive of b56dd3a4).
# CLAUDE 2026-12-25 (lane DW): lane D1's link differential on the panel (probes-d1/build.sh linkcli + lcpanel.sh, not
# changed) for two trees: this one and the base claude/p4j-r6fix (b56dd3a4, git archive in scratch). Each linkcli
# decodes p4j-r6fix's frame of every panel file and policy 7-12 at one thread and checks every block it decodes
# through the links; its LINKDIFF totals count those blocks. Equal block counts in both logs = lane DW's smaller
# b4_inverse_heap(m, 1) changes no fusing decision of frame.c j_fusable() on the panel (and every fused block of
# this tree decodes exactly through lane DW's walk).
#   sh lcpanel.sh LOGDIR
H=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$H/../../.." && pwd)
L=$1
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7
BT=$S/basetree/research/native59/phase4j
WRAP=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
OPT="-O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra"
LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
mkdir -p "$S/lc"
for side in new base; do
  if [ $side = new ]; then p=$H; else p=$BT; fi
  INC="-I$p/probes-d1 -I$p -I$WRAP -I$root/src"
  cc $OPT $INC -DP4J_CLI_POLICY=B4_PJM_MIX -Dpjm_dec_links=probe_dec_links -c "$p/frame.c" -o "$S/lc/frame-$side.o"
  cc $OPT $INC -DP4J_CLI_POLICY=B4_PJM_MIX "$p/cli.c" "$S/lc/frame-$side.o" "$p/sort.c" "$p/probes-d1/linkdiff.c" \
      "$p/model/pjm.c" $LIBS -o "$S/lc/linkcli-$side"
done
# lane D1's lcpanel.sh with the base binary p4j-r6fix and its own temporary folder
sed -e 's|/bench/bin/p4j-r6p0|/bench/bin/p4j-r6fix|' -e 's|scratchpad/d1/lcp|scratchpad/r7/lcp|' "$H/probes-d1/lcpanel.sh" > "$S/lc/lcpanel.sh"
for side in new base; do
  sh "$S/lc/lcpanel.sh" "$S/lc/linkcli-$side" > "$L/lcpanel-$side.log" 2>&1
  echo "$side: lines $(wc -l < "$L/lcpanel-$side.log") not-ok $(grep -vc ' rc 0 ok ' "$L/lcpanel-$side.log") blocks $(grep -o 'LINKDIFF blocks [0-9]*' "$L/lcpanel-$side.log" | awk '{s+=$3} END{print s+0}') DIFFER $(grep -o 'DIFFER [0-9]*' "$L/lcpanel-$side.log" | awk '{s+=$2} END{print s+0}')"
done
if diff "$L/lcpanel-base.log" "$L/lcpanel-new.log" > /dev/null; then echo "LCPANEL SAME"; else echo "LCPANEL logs differ"; fi
