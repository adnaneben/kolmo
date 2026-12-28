#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code (after probes-r7/proofs_r7.sh). Lane R7C's proofs on the
# committed tree (HEAD) and the bench binary bench/bin/p4j-r7c, as parallel jobs after the bench sessions. Every step
# waits for the quiet-window log to end in " end ". One log per step in probes-r7c/logs/.
#   bash probes-r7c/proofs_r7c.sh [JOB...]   JOB: tests frames vab walk review (default: all)
#   tests   build.sh equiv suite ttest heap damage walk1; model/test.sh; build.sh cli (CLI_NAMES=r7c) and its machine code
#           against bench/bin/p4j-r7c; probes-d1 pjtest_links
#   frames  panel_cmp.sh p4j-r7 -> p4j-r7c, policies 7-12, threads 1 2 4 8 16 (levels-speed files.tsv, the R7 list)
#   vab     probes-r7/vab_r7.sh (lane EN's sorter proofs; its exit statuses fixed by R7C), re-run once
#   walk    lane DW's walk differential at full size (-O2) against the base tree b56dd3a4
#   review  the R7 review's tests (claude/p4j-r7-review, verify-r7-review/: guard sa ring encheap, fuzz ts lanes compact
#           default big) on this tree against the base tree b56dd3a4, as the review ran them
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7c/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
L=$H/probes-r7c/logs
FILES=$V/levels-speed-20261216/files.tsv
export DAMAGE_FILES="$V/impact/corpus/dev-small/xml__silesia-xml-1m $V/impact/corpus/dev/audio__esc50-1-100032 $V/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"
mkdir -p $S $L
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
step() { # LOG CMD...: one step, its exit status and times in its log
  local log=$1; shift; qw
  echo "start $(date -u +%FT%TZ) load $(ld): $*" > "$log"
  "$@" >> "$log" 2>&1; local rc=$?
  echo "rc=$rc end $(date -u +%FT%TZ) load $(ld)" >> "$log"
}
basetree() { [ -d $S/basetree/research/native59/phase4j ] || { mkdir -p $S/basetree && git -C "$W" archive b56dd3a4 research/native59 src tests/independence | tar -x -C $S/basetree; }; }
job_tests() {
  for t in equiv suite ttest heap damage walk1; do step "$L/final-$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/final-model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/final-cli.log" env CLI_NAMES=r7c nice -n 10 bash "$H/build.sh" cli
  step "$L/final-cli-text.log" sh -c "sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-r7c' '$B/p4j-r7c'; shasum -a 256 '$W/build/p4j/p4j-r7c' '$B/p4j-r7c'"
  step "$L/final-pjlinks.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' pjtest '$S/pjt' && sh '$H/probes-d1/pjtest_links.sh' '$S/pjt' '$BWT' '$S/pjlinks'; r=\$?; for f in '$S'/pjlinks/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
}
job_frames() {
  step "$L/final-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 4 8 16" sh "$H/panel_cmp.sh" "$B/p4j-r7" "$B/p4j-r7c" "$S/pc" "$FILES"
}
job_vab() { step "$L/final-vab.log" sh "$H/probes-r7/vab_r7.sh" "$L/vab"; }
job_walk() {
  basetree
  step "$L/dw-walkdiff.log" sh -c "sh '$H/probes-dw/build.sh' walkdiff-o2 -O2 && nice -n 10 '$W/build/p4j-dw/walkdiff-o2'"
}
job_review() {
  basetree
  local R=$S/mytree
  rm -rf $R; mkdir -p $R
  git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C $R
  git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C $R
  local RP=$R/research/native59/phase4j BP=$S/basetree/research/native59/phase4j
  for t in guard sa ring encheap; do step "$L/review-$t.log" sh "$RP/verify-r7-review/verify.sh" "$BP" $t; done
  for v in ts lanes compact default big; do step "$L/review-fuzz-$v.log" sh "$RP/verify-r7-review/fuzz.sh" "$BP" $v; done
}
jobs=${*:-tests frames vab walk review}
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
for j in $jobs; do ( job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/proofs.log" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($jobs)" >> "$L/proofs.log"
