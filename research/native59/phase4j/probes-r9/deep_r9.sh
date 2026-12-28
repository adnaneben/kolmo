#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code. Re-runs lane DC's deep.sh (proofs_r9.sh step dc-deep) after
# R9's fix of probes-dc/mkpair.sh (pjm_enc_tx_counted renamed in both copies; the first run failed to link with a
# duplicate symbol). Runs in chain three's slot once that chain is done, so the proofs stay at three jobs, under the
# proof-suite lock proofs_r9.sh holds; scratch under TMPDIR=$S.
#   sh probes-r9/deep_r9.sh
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
H=$(cd "$(dirname "$0")/.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r9/proofs
L=$H/probes-r9/logs/proofs
until grep -q 'CHAIN three DONE' "$L/summary.txt"; do sleep 60; done
while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 120; done
log=$L/dc-deep-rerun.log
echo "start $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg): deep.sh after the mkpair.sh fix" > "$log"
TMPDIR=$S sh "$H/probes-dc/deep.sh" "$S/basetree/research/native59/phase4j/model/pjm.c" "$S/deep" >> "$log" 2>&1; rc=$?
echo "rc=$rc end $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" >> "$log"
echo "dc-deep-rerun rc=$rc $(date -u +%FT%TZ)" >> "$L/summary.txt"
