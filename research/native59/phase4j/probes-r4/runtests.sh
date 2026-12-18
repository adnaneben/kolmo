#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4): new file, not Codex code. The integrator's test runner of round 4 (the scratch paths
# it ran with are kept). TAG.tar is an archive of one commit (phase4j, phase4b, src, tests/independence), so each
# merge was tested from its own copy. model/test.sh needs the block-sorted strings of model/mkbwt.sh ($S/bwt).
# R4 integrator test runner: runtests.sh TAG  (expects $S/TAG.tar, an archive of one commit)
# Runs build.sh equiv suite ttest heap longrun damage cli, then panel_builds.sh with 4 builds; model/test.sh if MODEL=1.
set -u
S=/private/tmp/claude-501/s/022577916842/scratchpad/r4
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
T=$S/t-$1; rm -rf "$T"; mkdir -p "$T"; tar -xf "$S/$1.tar" -C "$T"
P=$T/research/native59/phase4j
L=$S/log-$1; rm -rf "$L"; mkdir -p "$L"
TRIAL_HEAP_FILES="$(tr '\n' ' ' < $S/panel30.txt)"; export TRIAL_HEAP_FILES
I=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
DAMAGE_FILES="$I/impact/corpus/dev-small/xml__silesia-xml-1m $I/impact/corpus/dev/audio__esc50-1-100032 $I/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"; export DAMAGE_FILES
v=${CLI_NAMES:-r4}; export CLI_NAMES=$v; v=${v%% *}
st=0
for t in ${TARGETS:-equiv suite ttest heap longrun damage cli}; do
  if sh "$P/build.sh" $t > "$L/$t.log" 2>&1; then echo "PASS $t"; else echo "FAIL $t (rc $?)"; st=1; fi
done
d=$T/build/p4j
if [ "${PANEL:-1}" = 1 ]; then
  if sh "$P/panel_builds.sh" "$d/p4j-$v" "$S/pb-$1" $B/panel-quick.tsv $B/panel-rest.tsv -- "$d/p4j-$v-scalar" "$d/p4j-$v-x86" "$d/p4j-$v-x86-scalar" > "$L/panel_builds.log" 2>&1; then echo "PASS panel_builds $(tail -1 $L/panel_builds.log) $(grep -c '^ok' $L/panel_builds.log)"; else echo "FAIL panel_builds: $(tail -1 $L/panel_builds.log)"; st=1; fi
  rm -rf "$S/pb-$1"
fi
if [ "${MODEL:-0}" = 1 ]; then
  sh "$P/model/build.sh" > "$L/model-build.log" 2>&1 || { echo "FAIL model build"; st=1; }
  [ -d "$S/bwt" ] || sh "$P/model/mkbwt.sh" "$S/bwt" > "$L/mkbwt.log" 2>&1 || { echo "FAIL mkbwt"; st=1; }
  if sh "$P/model/test.sh" "$S/bwt" "$L/model" > "$L/model-test.log" 2>&1; then echo "PASS model/test.sh"; else echo "FAIL model/test.sh"; st=1; fi
  tail -15 "$L/model-test.log"
fi
echo "DONE $1 st=$st"
