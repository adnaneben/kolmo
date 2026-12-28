#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane GT): new file, test only. ROUND7.md section 3's base proofs that build from this tree, one
# after another, logs in probes-gt/logs/base_*.log (each ends with "TARGET rc=N"): build.sh equiv, suite, ttest, heap,
# damage (lane R5's three DAMAGE_FILES; the walk input and damage_rows come with the target), model/test.sh.
#   sh base_proofs.sh
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
L=$here/probes-gt/logs
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
git -C "$root" rev-parse HEAD > "$L/base_head.txt"; git -C "$root" status --short >> "$L/base_head.txt"
for t in equiv suite ttest heap; do
    nice -n 10 sh "$here/build.sh" $t > "$L/base_$t.log" 2>&1; echo "$t rc=$?" >> "$L/base_$t.log"
done
DAMAGE_FILES="$C/impact/corpus/dev-small/xml__silesia-xml-1m $C/impact/corpus/dev/audio__esc50-1-100032 $C/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf" \
    nice -n 10 sh "$here/build.sh" damage > "$L/base_damage.log" 2>&1; echo "damage rc=$?" >> "$L/base_damage.log"
nice -n 10 sh "$here/model/test.sh" > "$L/base_model.log" 2>&1; echo "model rc=$?" >> "$L/base_model.log"
echo BASE DONE
