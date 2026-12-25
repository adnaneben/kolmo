#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. The proofs of the round-6 integration (plan/ROUND6.md
# section 5 steps 2-5 and the base proofs of section 3), run as parallel jobs after the stacking sessions (never during
# a timing: every step waits for the quiet-window log to end in " end "). One log per step in probes-r6/logs/.
#   bash probes-r6/proofs.sh [JOB...]     JOB: mergeE1 mergeD1 tests diffbase diffg2 frames tsan   (default: all)
# Binaries: bench/bin/p4j-rf (the base), p4j-r6-s2 (after E1; = after D2), p4j-r6-s4 (after D1), p4j-r6 (after G2).
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_9f513b26-bba-7/research/native59/phase4j
S=/private/tmp/claude-501/s/022577916842/scratchpad/r6
L=$H/probes-r6/logs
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
bsteps() { # DIR PREFIX TARGET...: build.sh targets in the phase4j folder DIR
  local dir=$1 pre=$2; shift 2
  for t in "$@"; do step "$L/$pre-$t.log" nice -n 10 bash "$dir/build.sh" "$t"; done
}
mergetree() { # COMMIT NAME TARGET...: the checks after one merge, in a source tree of that merge commit
  local c=$1 nm=$2; shift 2
  rm -rf "$S/tree-$nm"; sh "$H/probes-r6/mktree.sh" "$c" "$S/tree-$nm" > "$L/$nm-tree.log" 2>&1
  bsteps "$S/tree-$nm/research/native59/phase4j" "$nm" "$@"
}
job_mergeE1() { mergetree 07023e1a e1 heap equiv; }
job_mergeD1() { mergetree 4d40de0b d1 heap damage equiv; }
job_tests() {
  bsteps "$H" final equiv suite ttest heap damage
  step "$L/final-ttest_big.log" nice -n 10 "$H/../../../build/p4j/ttest" big
  step "$L/final-model.log" sh -c "cd '$H/model' && sh build.sh && sh test.sh '/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/final-vab.log" sh "$H/probes-e1/vabproofs.sh" "$L/vab"
  step "$L/final-r6l.log" sh -c "sh '$H/probes-r6l/build.sh' r6l && sh '$H/probes-r6l/run.sh' check"
}
job_diffbase() { step "$L/final-r6diff-base.log" env JOBS=2 TMP=$S/diffb python3 -I "$H/probes-r6/r6diff.py" "$L/final-r6diff-base.tsv" diffgen:0-400 vgen; }
job_diffg2()   { step "$L/final-r6diff-g2.log" env JOBS=2 TMP=$S/diffg python3 -I "$H/probes-r6/r6diff.py" "$L/final-r6diff-g2.tsv" held tune; }
job_frames() {
  step "$L/final-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 4 8 16" sh "$H/panel_cmp.sh" "$B/p4j-rf" "$B/p4j-r6" "$S/pc" "$FILES"
  step "$L/e1-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 4 8 16" sh "$H/panel_cmp.sh" "$B/p4j-rf" "$B/p4j-r6-s2" "$S/pc" "$FILES"
  step "$L/d1-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$H/panel_cmp.sh" "$B/p4j-rf" "$B/p4j-r6-s4" "$S/pc" "$FILES"
  for p in 7 8 9 10 11 12; do
    step "$L/final-threads-p$p.log" env KW_POLICY=$p THREADS="1 2 3 4 8 16" sh "$H/panel_threads.sh" "$B/p4j-r6" "$S/pt" "$FILES"
  done
  step "$L/final-oldframes.log" sh "$H/probes-d1/threads.sh" "$B/p4j-r6"
}
job_tsan() {
  step "$L/final-tsan-r5.log" env TMP_T=$S/tsan sh "$H/probes-r5/tsan_r5.sh" "$L/final-tsan-r5.out"
  step "$L/final-tsan-e1.log" env TMP_T=$S/tsan sh "$H/probes-e1/tsan_e1.sh" "$L/final-tsan-e1.out"
  step "$L/final-tsan-m1ts.log" env TMP_T=$S/tsan-ts TSAN_FLAGS="-DP4J_TEST_SCALE -DPJM_SEG_BYTES=4096" SIZES="1048577 3145728" sh "$H/probes-m1/tsan.sh" "$L/final-tsan-m1ts.out"
  # lane G2's script reads two generated inputs from lane G2's scratch folders (deleted after lane G2): make them again
  local G=/private/tmp/claude-501/s/022577916842/scratchpad/g2
  mkdir -p $G/tune $G/held
  [ -f $G/tune/my_rshare1.5_33M ] || python3 -I $G/mygen.py rshare1.5_33M $G/tune/my_rshare1.5_33M
  [ -f $G/held/ab_ABA_51M ] || python3 -I "$H/probes-g2/heldgen.py" ab_ABA_51M $G/held/ab_ABA_51M
  step "$L/final-tsan-g2.log" sh "$H/probes-g2/tsan_g2.sh" "$L/final-tsan-g2.out"
  rm -f $G/tune/my_rshare1.5_33M $G/held/ab_ABA_51M
}
# per-file peaks (run alone, after the others): encoder ru_maxrss / footprint, max of 3 alternated runs (lane M1's
# mem.py), and decoder, max of 3 alternated decodes (lane D1's peaks.sh), p4j-rf against p4j-r6, policies 7-12, 1T, 4T
job_peaks() {
  step "$L/final-encpeaks.log" env TMP_M1=$S/mem python3 -I "$H/probes-m1/mem.py" "$L/final-encpeaks.tsv" 3 1,4 \
      7,8,9,10,11,12 def "$B/p4j-rf,$B/p4j-r6" $(cut -f4 "$FILES")
  step "$L/final-decpeaks.log" sh "$H/probes-d1/peaks.sh" "$B/p4j-rf" "$B/p4j-r6"
}
jobs=${*:-mergeE1 mergeD1 tests diffbase diffg2 frames tsan}
for j in $jobs; do ( job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/proofs.log" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ)" >> "$L/proofs.log"
