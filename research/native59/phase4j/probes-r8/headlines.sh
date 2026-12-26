#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code (probes-r7/headlines.sh for round 8). Each merged lane's own
# headline re-measured on the integrated tree with the lane's own harness (ROUND8.md section 5: "a plain merge once
# silently lost a lane's saving"). The bench-level headlines are in the stacking tables (probes-r8/stack_r8.py).
#   il   lane IL's cyc_ab.sh: one-thread sort cycles of the base sorter (ef762266) against this tree's sort.c (vab `one`),
#        on lane IL's eight small-alphabet files (probes-il/small.txt), 7 rounds, A/A arm (lane IL: -3.25%, A/A +0.37%)
#   bf   lane BF's bfcyc: model encode of this pjm.c, pjm_enc_tx() against pjm_enc_tx_counted() (counts handed in), lite
#        and fast, 33 block-sorted strings, 5 reps (lane BF: lite -1.434 c/B, fast -1.493, A/A about 0)
#   el   lane EL's elab.py: model encode (elcyc) of the base pjm.c against this pjm.c, lite and mix, 5 rounds x 3 reps,
#        A/A arm (lane EL, quiet: lite -3.88%, mix -2.78%)
#   dc   lane DC's devdec.py STAT=min: whole fast 1T decode, p4j-r7c against p4j-r8 (and lane DC's p4j-dc), 7 rounds,
#        A/A arm, 29 and 30 files and the 12 fused files (lane DC: 29 files -1.44%, fused -2.69%)
#   bash probes-r8/headlines.sh LOGDIR [il] [bf] [el] [dc]
set -u
here=$(cd "$(dirname "$0")/.." && pwd -P); root=$(cd "$here/../../.." && pwd -P)
L=$1; shift
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
S=/private/tmp/claude-501/s/022577916842/scratchpad/r8/head
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
mkdir -p "$S" "$L"
ld() { uptime | sed 's/.*averages*: //'; }
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 180; done; }
for j in ${*:-il bf el dc}; do
  qw
  case $j in
    il) { echo "# load $(ld)"; nice -n 10 sh "$here/probes-il/build.sh" vab && cp "$root/build/p4j/il/vab" "$S/vab_aa" &&
          bash "$here/probes-il/cyc_ab.sh" 1 7 "$root/build/p4j/il/vab:base $root/build/p4j/il/vab:new $S/vab_aa:base" $(cat "$here/probes-il/small.txt");
          echo "rc=$? load after $(ld)"; } > "$L/il-headline.log" 2>&1 ;;
    bf) { echo "# load $(ld)"; nice -n 10 sh "$here/probes-bf/build.sh" bfcyc &&
          for p in lite fast; do echo "== $p"; "$root/build/p4j/bf/bfcyc" -p $p -r 5 "$BWT"/*.b[0-9]; done;
          echo "rc=$? load after $(ld)"; } > "$L/bf-headline.log" 2>&1 ;;
    el) { echo "# load $(ld)"; [ -d "$S/basetree" ] || { mkdir -p "$S/basetree"; git -C "$root" archive ef762266 research/native59/phase4j/model | tar -x -C "$S/basetree"; }
          sh "$here/probes-el/mkel.sh" "$S/basetree/research/native59/phase4j/model/pjm.c" "$S/el-base" &&
          sh "$here/probes-el/mkel.sh" "$here/model/pjm.c" "$S/el-new" && cp "$S/el-base" "$S/el-aa" &&
          for p in lite mix; do python3 "$here/probes-el/elab.py" "$L/el-headline-$p.tsv" $p 5 3 base="$S/el-base" new="$S/el-new" aa="$S/el-aa" -- "$BWT"/*.b[0-9] | tail -n 6; done;
          echo "rc=$? load after $(ld)"; } > "$L/el-headline.log" 2>&1 ;;
    dc) { echo "# load $(ld)"; cp "$B/p4j-r7c" "$S/p4j-r7c-aa2";
          STAT=min python3 "$here/probes-dc/devdec.py" "$L/dc-headline.tsv" 7 base="$B/p4j-r7c" r8="$B/p4j-r8" dc="$B/p4j-dc" aa="$S/p4j-r7c-aa2" | tail -n 20;
          python3 "$here/probes-dc/devsplit.py" "$L/dc-headline.tsv" base r8 dc aa;
          echo "rc=$? load after $(ld)"; } > "$L/dc-headline.log" 2>&1 ;;
  esac
  echo "$j done $(date -u +%FT%TZ)"
done
