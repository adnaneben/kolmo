#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): lane RF's probes-rf/tests.sh, logs in probes-d1/logs. Not Codex code. The test chain, one log per step in LOGDIR
# (default probes-d1/logs): build.sh equiv, suite, ttest (with transform_big), heap (with trial_heap and the new
# exheap), damage under ASan+UBSan (lane R5's three DAMAGE_FILES plus the walk input), model/test.sh. Each step's
# exit status is printed; a failing step does not stop the others. STEPS narrows the build.sh steps
# (default "equiv suite ttest heap damage"); NOMODEL=1 skips model/test.sh.
#   sh probes-d1/tests.sh [LOGDIR]
here=$(cd "$(dirname "$0")/.." && pwd)
L=${1:-$here/probes-d1/logs}
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
export DAMAGE_FILES="$C/impact/corpus/dev-small/xml__silesia-xml-1m $C/impact/corpus/dev/audio__esc50-1-100032 $C/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"
cd "$here"
for s in ${STEPS:-equiv suite ttest heap damage}; do
    nice -n 10 bash build.sh $s > "$L/final-$s.log" 2>&1; echo "$s rc=$?" | tee -a "$L/final-$s.log"
done
# model/test.sh needs its own build (model/build.sh) and the block-sorted strings of mkbwt.sh (32 MiB blocks); an
# earlier lane's copy, made by Codex's unmodified sorter from the same panel files, is reused when present (BWTDIR).
if [ -z "${NOMODEL:-}" ]; then
    BWT=${BWTDIR:-/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt}
    { (cd model && sh build.sh && sh mkbwt.sh "$BWT" && sh test.sh "$BWT" "$L/model"); echo "model rc=$?"; } > "$L/final-model.log" 2>&1
    tail -n 1 "$L/final-model.log"
    for f in "$L"/model/*.log; do echo "$(basename "$f" .log): $(tail -n 1 "$f")"; done | tee -a "$L/final-model.log"
fi
echo "TESTS DONE"
