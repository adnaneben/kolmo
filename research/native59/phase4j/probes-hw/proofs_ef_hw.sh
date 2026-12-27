#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane HW): test only. Three of ROUND9.md 3.0's base proofs failed in proofs_hw.sh for a reason in
# the harness, not in HW's code: with claude/p4j-r8 (8e55f739) as the base tree,
#   dc-deep      probes-dc/deeppatch.py asserts that choose_depths()'s closing block occurs once; lane BF's
#                depths_from_counts() (round 8) repeats it, so the patch refuses the base pjm.c itself;
#   review-sa,   verify-r7-review/verify.sh renames the base's b4_sa, b4_forward, b4_forward_col, b4_sort_par_heap but
#   review-sabig not lane BF's new b4_forward_col_counted, so the base sort.o and the tree's sort.c collide at link.
# Round 8's own proofs (probes-r8/proofs_r8.sh) ran these with ef762266 (round 8's base, before BF) as the base tree.
# This does the same against this tree (HW changes neither sort.c nor choose_depths()), under
# bench/locks/proof-suite.lock; logs probes-hw/logs/proofs/dc-deep-ef.log, review-sa-ef.log, review-sabig-ef.log.
#   proofs_ef_hw.sh SCRATCH
set -u
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
S=$1; L=$H/probes-hw/logs/proofs
lock=$B/locks/proof-suite.lock
until tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " && [ ! -e "$B/locks/quiet-request" ] && mkdir "$lock" 2>/dev/null; do sleep 60; done
echo "HW $(date -u +%FT%TZ) proofs_ef_hw.sh (1 job)" > "$lock/owner"
trap 'rm -rf "$lock"' EXIT
mkdir -p "$S"
if [ ! -d "$S/basetree-ef/research/native59/phase4j" ]; then
  mkdir -p "$S/basetree-ef"
  git -C "$W" archive ef762266 research/native59 src tests/independence | tar -x -C "$S/basetree-ef"
fi
BP=$S/basetree-ef/research/native59/phase4j
step() {
  log=$1; shift
  { echo "start $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg): $*"; nice -n 10 "$@"; rc=$?
    echo "rc=$rc end $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)"; } > "$log" 2>&1
  echo "$(basename "$log" .log) rc=$(tail -n 1 "$log" | sed 's/^rc=\([0-9]*\).*/\1/') $(date -u +%FT%TZ)" >> "$L/summary.txt"
}
step "$L/dc-deep-ef.log" sh "$H/probes-dc/deep.sh" "$BP/model/pjm.c" "$S/deep"
# this tree with claude/p4j-r7-review's verify-r7-review, as proofs_hw.sh builds it
R=$S/mytree-ef; rm -rf "$R"; mkdir -p "$R"
git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C "$R"
git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C "$R"
for t in sa sabig; do step "$L/review-$t-ef.log" env OUT=$S/r7review-ef sh "$R/research/native59/phase4j/verify-r7-review/verify.sh" "$BP" $t; done
echo "EF PROOFS DONE $(date -u +%FT%TZ)" >> "$L/summary.txt"
