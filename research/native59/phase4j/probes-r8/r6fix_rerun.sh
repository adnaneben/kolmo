#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code. Reruns proofs_r8.sh's two r6fix differential steps (job diff's
# final-fd-r6fix and job bf's bf-chk-r6fix) after their first run stopped at start: the scratch copy of verify-r7f
# (scratchpad/r8/vf) lacked probes-g2/ (oracle-tune.tsv, heldgen.py), probes-rf/ and probes-p/, which
# probes-r6fix/inputs3.py reads relative to its own folder. Same commands and environment as proofs_r8.sh.
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r8/proofs
VF=/private/tmp/claude-501/s/022577916842/scratchpad/r8/vf/research/native59/phase4j/verify-r7f/fdiff7.py
L=$H/probes-r8/logs
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
step() {
  local log=$1; shift; qw
  echo "start $(date -u +%FT%TZ) load $(ld): $*" > "$log"
  "$@" >> "$log" 2>&1; local rc=$?
  echo "rc=$rc end $(date -u +%FT%TZ) load $(ld)" >> "$log"
}
step "$L/final-fd-r6fix.log" env NEW=$B/p4j-r8 BASE=$B/p4j-r7c TMP=$S/fd6 ENC="1 4" DEC="1 4" JOBS=2 \
    python3 -I "$VF" "$L/final-fd-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen &
step "$L/bf-chk-r6fix.log" env NEW=$W/build/p4j/bf/p4j-bf-chk BASE=$B/p4j-r7c TMP=$S/fdc6 ENC="1 4" DEC="1" JOBS=2 POLICIES=8 \
    python3 -I "$VF" "$L/bf-chk-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen &
wait
echo "R6FIX RERUN DONE $(date -u +%FT%TZ)" >> "$L/proofs.log"
