#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code (probes-r6/proofs.sh for round 7). The checks after each merge
# (plan/ROUND7.md section 5 and 8.1) and the base proofs of section 3 on the integrated tree, run as parallel jobs after
# the stacking sessions. Every lane's code file is untouched by the later merges (probes-r7/logs/hunkcmp.log: each
# merge applied the lane's hunk bodies exactly; the code files of GT, DW, DR and EN are disjoint), so the lane-specific
# checks run on the final tree, and the frames of every stage binary are checked against p4j-r6fix.
# Every step waits for the quiet-window log to end in " end ". One log per step in probes-r7/logs/.
#   bash probes-r7/proofs_r7.sh [JOB...]   JOB: tests diff difflite frames tsan walk gt review peaks (default: all but peaks)
# Binaries: bench/bin/p4j-r6fix (the base), p4j-r7-s1 (+GT), p4j-r7-s2 (+DW), p4j-r7-s3 (+DR), p4j-r7 (+EN).
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
L=$H/probes-r7/logs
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
  for t in equiv suite ttest heap damage; do step "$L/final-$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/final-model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/final-cli.log" env CLI_NAMES=r7 nice -n 10 bash "$H/build.sh" cli
  step "$L/final-cli-text.log" sh "$H/probes-r6/textcmp.sh" "$W/build/p4j/p4j-r7" "$B/p4j-r7"
  step "$L/final-panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-r7" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-r7-scalar" "$W/build/p4j/p4j-r7-x86" "$W/build/p4j/p4j-r7-x86-scalar"
  step "$L/final-pjlinks.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' pjtest '$S/pjt' && sh '$H/probes-d1/pjtest_links.sh' '$S/pjt' '$BWT' '$S/pjlinks'; r=\$?; for f in '$S'/pjlinks/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
}
job_diff()     { step "$L/final-r7diff.log" env JOBS=2 TMP=$S/diff python3 -I "$H/probes-r7/r7diff.py" "$L/final-r7diff.tsv" diffgen:0-400 vgen; }
job_difflite() { step "$L/final-r7diff-lite.log" env JOBS=2 TMP=$S/difflite python3 -I "$H/probes-r7/r7diff.py" "$L/final-r7diff-lite.tsv" r6fix:oos r6fix:ho r6fix:held r6fix:tune xgen; }
job_frames() {
  step "$L/final-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 3 4 8 16" sh "$H/panel_cmp.sh" "$B/p4j-r6fix" "$B/p4j-r7" "$S/pc" "$FILES"
  for s in s1 s2 s3; do
    step "$L/$s-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$H/panel_cmp.sh" "$B/p4j-r6fix" "$B/p4j-r7-$s" "$S/pc" "$FILES"
  done
  step "$L/final-oldframes.log" sh "$H/probes-r7/threads_r7.sh" "$B/p4j-r7"
}
job_tsan() {
  step "$L/final-tsan.log" env TMP_T=$S/tsan sh "$H/probes-r7/tsan_r7.sh" "$L/final-tsan.out"
  step "$L/final-vab.log" sh "$H/probes-r7/vab_r7.sh" "$L/vab"
}
job_walk() { # lane DW's checks: walk differential at full size (-O2), heap bound against the base, fused blocks on the panel
  basetree
  step "$L/dw-walkdiff.log" sh -c "sh '$H/probes-dw/build.sh' walkdiff-o2 -O2 && nice -n 10 '$W/build/p4j-dw/walkdiff-o2'"
  step "$L/dw-heapcmp.log" sh -c "sh '$H/probes-dw/build.sh' heapcmp && '$W/build/p4j-dw/heapcmp'"
  step "$L/dw-lcpanel.log" sh "$H/probes-r7/lcpanel_r7.sh" "$L"
}
job_gt() { # lane GT's guard check on the guard sets: guard decisions at 1-16 threads, frames at 1, 4, 16 = p4j-r6fix@1
  local G=$S/gtgen; mkdir -p $G
  step "$L/gt-build.log" sh "$H/probes-r6fix/build_probe.sh" probes-gt/gtcheck.c "$S/gtcheck"
  step "$L/gt-gtdiff.log" env NEW=$B/p4j-r7 PROBE=$S/gtcheck JOBS=2 TMP=$S/gtdiff python3 -I "$H/probes-gt/gtdiff.py" "$L/gt-gtdiff.tsv" tune held oos ho x host
}
job_review() {
  basetree
  local R=$S/mytree
  rm -rf $R; mkdir -p $R
  git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C $R
  git -C "$W" archive claude/p4j-r6-review research/native59/phase4j/verify-r6-review | tar -x -C $R
  local RP=$R/research/native59/phase4j BP=$S/basetree/research/native59/phase4j
  for t in links sa ring guard; do step "$L/review-$t.log" sh "$RP/verify-r6-review/verify.sh" "$BP" $t; done
  for v in default compact ts; do step "$L/review-fuzz-$v.log" sh "$RP/verify-r6-review/fuzz.sh" "$BP" $v; done
}
# per-file peaks (run alone, after the others): encoder ru_maxrss / footprint, max of 3 alternated runs (lane M1's
# mem.py), and decoder, max of 3 alternated decodes (lane D1's peaks.sh), p4j-r6fix against p4j-r7, policies 7-12, 1T, 4T
job_peaks() {
  step "$L/final-encpeaks.log" env TMP_M1=$S/mem python3 -I "$H/probes-m1/mem.py" "$L/final-encpeaks.tsv" 3 1,4 \
      7,8,9,10,11,12 def "$B/p4j-r6fix,$B/p4j-r7" $(cut -f4 "$FILES")
  step "$L/final-decpeaks.log" sh "$H/probes-r7/peaks_r7.sh" "$B/p4j-r6fix" "$B/p4j-r7"
}
jobs=${*:-tests diff difflite frames tsan walk gt review}
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
for j in $jobs; do ( job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/proofs.log" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($jobs)" >> "$L/proofs.log"
