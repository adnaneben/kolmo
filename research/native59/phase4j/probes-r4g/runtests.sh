#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4G): new file, not Codex code. Proofs (c) and (d) of lanes/R4G.md on the working tree:
# panel_cmp.sh p4j-r4f against NEWBIN (30 panel files x policies 7-12 x threads 1 and 4: frames byte-identical, both
# decoders exact), then build.sh equiv and damage (ASan+UBSan; R4F's damage files), then model/test.sh.
# Adapted from probes-r4f/runtests.sh. Logs in probes-r4g/logs/tests/.
#   runtests.sh NEWBIN          (SKIP_PANEL=1 skips panel_cmp; TARGETS overrides "equiv damage")
set -u
NEW=$1
P=$(cd "$(dirname "$0")/.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r4g
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
I=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
L=$P/probes-r4g/logs/tests; mkdir -p "$L" "$S"
DAMAGE_FILES="$I/impact/corpus/dev-small/xml__silesia-xml-1m $I/impact/corpus/dev/audio__esc50-1-100032 $I/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"; export DAMAGE_FILES
st=0
if [ -z "${SKIP_PANEL:-}" ]; then
  if POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$P/panel_cmp.sh" "$B/bin/p4j-r4f" "$NEW" "$S/pc" $B/panel-quick.tsv $B/panel-rest.tsv > "$L/panel_cmp.log" 2>&1
  then echo "PASS panel_cmp $(tail -1 $L/panel_cmp.log)"; else echo "FAIL panel_cmp: $(tail -1 $L/panel_cmp.log)"; st=1; fi
  rm -rf "$S/pc"
fi
for t in ${TARGETS:-equiv damage}; do
  if sh "$P/build.sh" $t > "$L/$t.log" 2>&1; then echo "PASS $t"; else echo "FAIL $t (rc $?)"; st=1; fi
done
sh "$P/model/build.sh" > "$L/model-build.log" 2>&1 || { echo "FAIL model build"; st=1; }
[ -d "$S/bwt" ] || sh "$P/model/mkbwt.sh" "$S/bwt" > "$L/mkbwt.log" 2>&1 || { echo "FAIL mkbwt"; st=1; }
if sh "$P/model/test.sh" "$S/bwt" "$S/model" > "$L/model-test.log" 2>&1; then echo "PASS model/test.sh"; else echo "FAIL model/test.sh"; st=1; fi
tail -15 "$L/model-test.log"
echo "DONE st=$st"
