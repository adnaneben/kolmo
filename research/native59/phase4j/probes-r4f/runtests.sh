#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4F): new file, not Codex code. The merge tests of lanes/R4.md on the working tree (adapted
# from probes-r4/runtests.sh, without the archive step): build.sh equiv suite ttest heap longrun damage cli, then
# panel_builds.sh (native, scalar, x86-64, x86-64 scalar) and model/test.sh. Logs in probes-r4f/logs/tests/.
#   runtests.sh
set -u
P=$(cd "$(dirname "$0")/.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r4f
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
I=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
L=$P/probes-r4f/logs/tests; mkdir -p "$L" "$S"
TRIAL_HEAP_FILES="$(cut -f4 $B/panel-quick.tsv $B/panel-rest.tsv | tr '\n' ' ')"; export TRIAL_HEAP_FILES
DAMAGE_FILES="$I/impact/corpus/dev-small/xml__silesia-xml-1m $I/impact/corpus/dev/audio__esc50-1-100032 $I/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"; export DAMAGE_FILES
export CLI_NAMES=r4f
st=0
for t in ${TARGETS:-equiv suite ttest heap longrun damage cli}; do
  if sh "$P/build.sh" $t > "$L/$t.log" 2>&1; then echo "PASS $t"; else echo "FAIL $t (rc $?)"; st=1; fi
done
d=$(cd "$P/../../.." && pwd -P)/build/p4j
if sh "$P/panel_builds.sh" "$d/p4j-r4f" "$S/pb" $B/panel-quick.tsv $B/panel-rest.tsv -- "$d/p4j-r4f-scalar" "$d/p4j-r4f-x86" "$d/p4j-r4f-x86-scalar" > "$L/panel_builds.log" 2>&1; then echo "PASS panel_builds $(tail -1 $L/panel_builds.log)"; else echo "FAIL panel_builds: $(tail -1 $L/panel_builds.log)"; st=1; fi
rm -rf "$S/pb"
sh "$P/model/build.sh" > "$L/model-build.log" 2>&1 || { echo "FAIL model build"; st=1; }
[ -d "$S/bwt" ] || sh "$P/model/mkbwt.sh" "$S/bwt" > "$L/mkbwt.log" 2>&1 || { echo "FAIL mkbwt"; st=1; }
if sh "$P/model/test.sh" "$S/bwt" "$S/model" > "$L/model-test.log" 2>&1; then echo "PASS model/test.sh"; else echo "FAIL model/test.sh"; st=1; fi
tail -15 "$L/model-test.log"
echo "DONE st=$st"
