#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): lane D1's probes-d1/tests.sh with lane EN's log folder and two more steps. Not Codex
# code. One log per step in LOGDIR (default probes-en/logs): build.sh equiv, suite, ttest (with transform_big), heap
# (with trial_heap and exheap), damage under ASan+UBSan (lane R5's three DAMAGE_FILES plus the walk input),
# model/test.sh, then panel_builds.sh (this build against its -scalar, -x86 and -x86-scalar twins, 30 files, policies
# 7-12). Each step's exit status is printed; a failing step does not stop the others. STEPS narrows the build.sh steps;
# NOMODEL=1 skips model/test.sh; NOBUILDS=1 skips panel_builds.sh.
#   sh probes-en/tests.sh [LOGDIR]
here=$(cd "$(dirname "$0")/.." && pwd)
root=$(cd "$here/../../.." && pwd)
L=${1:-$here/probes-en/logs}
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
export DAMAGE_FILES="$C/impact/corpus/dev-small/xml__silesia-xml-1m $C/impact/corpus/dev/audio__esc50-1-100032 $C/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"
cd "$here"
for s in ${STEPS:-equiv suite ttest heap damage}; do
    nice -n 10 bash build.sh $s > "$L/final-$s.log" 2>&1; echo "$s rc=$?" | tee -a "$L/final-$s.log"
done
if [ -z "${NOMODEL:-}" ]; then
    BWT=${BWTDIR:-/private/tmp/claude-501/s/022577916842/scratchpad/en/bwt}
    { (cd model && sh build.sh && sh mkbwt.sh "$BWT" && sh test.sh "$BWT" "$L/model"); echo "model rc=$?"; } > "$L/final-model.log" 2>&1
    tail -n 1 "$L/final-model.log"
    for f in "$L"/model/*.log; do echo "$(basename "$f" .log): $(tail -n 1 "$f")"; done | tee -a "$L/final-model.log"
fi
if [ -z "${NOBUILDS:-}" ]; then
    b=$root/build/p4j/p4j-en
    sh panel_builds.sh "$b" /private/tmp/claude-501/s/022577916842/scratchpad/en/pb "$C/levels-speed-20261216/files.tsv" \
        -- "$b-scalar" "$b-x86" "$b-x86-scalar" > "$L/final-panel_builds.log" 2>&1
    echo "panel_builds rc=$?" | tee -a "$L/final-panel_builds.log"
fi
echo "TESTS DONE"
