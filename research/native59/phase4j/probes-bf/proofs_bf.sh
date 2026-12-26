#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code (after probes-r7c/proofs_r7c.sh). Lane BF's proofs (ROUND8.md
# section 3 "Lane BF" and the base proofs of 3.0) on the committed tree (HEAD) and the bench binary bench/bin/p4j-bf,
# against the base bench/bin/p4j-r7c, as parallel jobs. Every step waits for the quiet-window log to end in " end " and
# while any FINAL bench session (this lane's too) holds bench/locks/final-session.lock (another lane's: at most 45 minutes; this lane's: until it is released). One log per step
# in probes-bf/logs/ (start and end time, load, exit status).
#   bash probes-bf/proofs_bf.sh [JOB...]   JOB: tests frames sets chk gt vab review (default: all)
#   tests   build.sh equiv suite ttest heap damage; model/test.sh (the 33 strings); probes-d1 pjtest_links; build.sh cli
#           (CLI_NAMES=bf) and its machine code against bench/bin/p4j-bf; panel_builds (-scalar, -x86, -x86-scalar);
#           fncmp: every function with "dec" in its name of p4j-bf against p4j-r7c (must all be "same"), and the list of
#           every function common to both whose code differs
#   frames  panel_cmp.sh p4j-r7c -> p4j-bf, policies 7-12, threads 1 and 4
#   sets    verify-r7f's fdiff7.py (claude/p4j-r7-verify-frames, unchanged, from a git-archive copy in the scratch) with
#           NEW = p4j-bf, BASE = p4j-r7c: diffgen:0-399, vgen, oos, own6, own7, host (policies 7-12); encodes at 1 and 4
#           threads against BASE's one-thread frame, decodes at 1 and 4
#   chk     the same sets and R6FIX's (r6fix:tune, held, oos, ho) and xgen (policy 8) with NEW = build/p4j/bf/p4j-bf-chk
#           (BF_CHECK: every counted segment and auto decision checked, abort on a difference), encodes at 1 and 4
#   gt      lane GT's gtdiff.py on its guard sets (tune held oos ho x host) with NEW = p4j-bf, encodes at 1 and 4
#   vab     probes-r7/vab_r7.sh (lane EN's sorter proofs: names, check at T = 1 2 3 4 8 16, tiny, tsan, asan)
#   review  the R7 review's tests (claude/p4j-r7-review, verify-r7-review/: guard sa sabig ring; fuzz ts lanes compact
#           default big) on this tree against the base tree claude/p4j-r7c
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
LOCK=$V/native-perf-20261217/bench/locks/final-session.lock
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/bf/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/bf/bwt
VF=/private/tmp/claude-501/s/022577916842/scratchpad/bf/vf/research/native59/phase4j/verify-r7f/fdiff7.py
L=$H/probes-bf/logs
FILES=$V/levels-speed-20261216/files.tsv
export DAMAGE_FILES="$V/impact/corpus/dev-small/xml__silesia-xml-1m $V/impact/corpus/dev/audio__esc50-1-100032 $V/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"
mkdir -p $S $L
qw() {
  while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 180; done
  local w=0; while [ -d "$LOCK" ] && { grep -q "lane BF" "$LOCK/owner" 2>/dev/null || [ $w -lt 2700 ]; }; do sleep 60; w=$((w+60)); done
}
ld() { uptime | sed 's/.*load averages*: //'; }
step() { # LOG CMD...: one step, its exit status and times in its log
  local log=$1; shift; qw
  echo "start $(date -u +%FT%TZ) load $(ld): $*" > "$log"
  "$@" >> "$log" 2>&1; local rc=$?
  echo "rc=$rc end $(date -u +%FT%TZ) load $(ld)" >> "$log"
}
basetree() { [ -d $S/basetree/research/native59/phase4j ] || { mkdir -p $S/basetree && git -C "$W" archive claude/p4j-r7c research/native59 src tests/independence | tar -x -C $S/basetree; }; }
DECS="dec_runs dec_lite dec_mix dec_fast dec_strong dec_auto"
job_tests() {
  for t in equiv suite ttest heap damage; do step "$L/final-$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/final-model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/final-pjlinks.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' pjtest '$S/pjt' && sh '$H/probes-d1/pjtest_links.sh' '$S/pjt' '$BWT' '$S/pjlinks'; r=\$?; for f in '$S'/pjlinks/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/final-cli.log" env CLI_NAMES=bf nice -n 10 bash "$H/build.sh" cli
  step "$L/final-cli-text.log" sh -c "sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-bf' '$B/p4j-bf'; shasum -a 256 '$W/build/p4j/p4j-bf' '$B/p4j-bf'"
  step "$L/final-panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-bf" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-bf-scalar" "$W/build/p4j/p4j-bf-x86" "$W/build/p4j/p4j-bf-x86-scalar"
  step "$L/final-fncmp-dec.log" sh -c "otool -tv '$B/p4j-bf' | grep -E '^_[A-Za-z0-9_]*dec[A-Za-z0-9_]*:\$' | sed 's/^_//;s/:\$//' | sort -u > '$S/decs.txt'; sh '$H/probes-d2/fncmp.sh' '$B/p4j-r7c' '$B/p4j-bf' \$(cat '$S/decs.txt')"
  step "$L/final-fncmp-all.log" sh -c "for b in '$B/p4j-r7c' '$B/p4j-bf'; do otool -tv \$b | grep -E '^_[A-Za-z0-9_.]*:\$' | sed 's/^_//;s/:\$//' | sort -u; done | sort | uniq -d > '$S/fns.txt'; sh '$H/probes-d2/fncmp.sh' '$B/p4j-r7c' '$B/p4j-bf' \$(cat '$S/fns.txt') | grep -v ' same'; echo \"functions compared: \$(wc -l < '$S/fns.txt')\"; exit 0"
}
job_frames() {
  step "$L/final-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$H/panel_cmp.sh" "$B/p4j-r7c" "$B/p4j-bf" "$S/pc" "$FILES"
}
job_sets() {
  export NEW=$B/p4j-bf BASE=$B/p4j-r7c TMP=$S/fd ENC="1 4" DEC="1 4" JOBS=2
  step "$L/final-fd-sets.log" python3 -I "$VF" "$L/final-fd-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
}
job_chk() {
  export NEW=$W/build/p4j/bf/p4j-bf-chk BASE=$B/p4j-r7c TMP=$S/fdc ENC="1 4" DEC="1" JOBS=2
  step "$L/final-chk-build.log" nice -n 10 sh "$H/probes-bf/build.sh" cli-chk
  step "$L/final-chk-sets.log" python3 -I "$VF" "$L/final-chk-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
  step "$L/final-chk-r6fix.log" env POLICIES=8 python3 -I "$VF" "$L/final-chk-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen
}
job_gt() {
  step "$L/final-gt-build.log" sh "$H/probes-r6fix/build_probe.sh" probes-gt/gtcheck.c "$S/gtcheck"
  step "$L/final-gtdiff.log" env NEW=$B/p4j-bf PROBE=$S/gtcheck ENC="1 4" JOBS=2 TMP=$S/gtdiff python3 -I "$H/probes-gt/gtdiff.py" "$L/final-gtdiff.tsv" tune held oos ho x host
}
job_vab() { step "$L/final-vab.log" sh "$H/probes-r7/vab_r7.sh" "$L/vab"; }
job_review() {
  basetree
  local R=$S/mytree
  rm -rf $R; mkdir -p $R
  git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C $R
  git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C $R
  local RP=$R/research/native59/phase4j BP=$S/basetree/research/native59/phase4j
  for t in guard sa sabig ring; do step "$L/review-$t.log" env OUT=$S/r7review sh "$RP/verify-r7-review/verify.sh" "$BP" $t; done
  for v in ts lanes compact default big; do step "$L/review-fuzz-$v.log" env OUT=$S/r7review sh "$RP/verify-r7-review/fuzz.sh" "$BP" $v; done
}
jobs=${*:-tests frames sets chk gt vab review}
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
for j in $jobs; do ( job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/proofs.log" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($jobs)" >> "$L/proofs.log"
