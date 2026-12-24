#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, not Codex code. Lane G2's base proofs (plan/ROUND6.md section 3) on this tree,
# one log per step in LOGDIR (default probes-g2/logs), after probes-rf/tests.sh:
#   panel_cmp against p4j-rf (policies 7-12, threads 1 and 4; NEW = the binary given);
#   build.sh equiv, suite, ttest (exhaustive + transform_big), heap (heap_check, exheap, trial_heap), damage under
#   ASan+UBSan (lane R5's three DAMAGE_FILES and the walk input);
#   `ttest big`: build/p4j/ttest run with an argument (Codex's large ramps); must abort at assert(a[rows[0]]==a[0])
#   at the first ramp, as documented in lanes/R5.md section 6;
#   model/test.sh (13 steps) on the block-sorted panel strings (BWTDIR).
# Each step's exit status is printed; a failing step does not stop the others. STEPS narrows the list.
#   sh probes-g2/tests_g2.sh NEW [LOGDIR]
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
NEW=$1
L=${2:-$here/probes-g2/logs}
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$C/native-perf-20261217/bench
export DAMAGE_FILES="$C/impact/corpus/dev-small/xml__silesia-xml-1m $C/impact/corpus/dev/audio__esc50-1-100032 $C/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"
T=/private/tmp/claude-501/s/022577916842/scratchpad/g2/pcmp
cd "$here"
for s in ${STEPS:-panel equiv suite ttest ttestbig heap damage model}; do
    case $s in
        panel)
            POLICIES="7 8 9 10 11 12" THREADS="1 4" sh panel_cmp.sh "$B/bin/p4j-rf" "$NEW" "$T" "$B/panel-quick.tsv" "$B/panel-rest.tsv" \
                > "$L/final-panel_cmp.log" 2>&1; echo "panel_cmp rc=$?" | tee -a "$L/final-panel_cmp.log" ;;
        ttestbig)
            nice -n 10 "$root/build/p4j/ttest" big > "$L/final-ttest-big.log" 2>&1; echo "ttest big rc=$? (expected: abort)" >> "$L/final-ttest-big.log"
            tail -n 3 "$L/final-ttest-big.log" ;;
        model)
            BWT=${BWTDIR:-/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt}
            { (cd model && sh build.sh && sh test.sh "$BWT" "$L/model"); echo "model rc=$?"; } > "$L/final-model.log" 2>&1
            for f in "$L"/model/*.log; do echo "$(basename "$f" .log): $(tail -n 1 "$f")"; done >> "$L/final-model.log"
            tail -n 14 "$L/final-model.log" ;;
        *)
            nice -n 10 bash build.sh "$s" > "$L/final-$s.log" 2>&1; echo "$s rc=$?" | tee -a "$L/final-$s.log" ;;
    esac
done
echo "TESTS DONE"
