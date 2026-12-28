#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane EL): new file, not Codex code (after probes-r7c/proofs_r7c.sh and probes-r7/proofs_r7.sh).
# Lane EL's proofs (plan/ROUND8.md 3.0 base proofs and lane EL's own) on the committed tree (HEAD) and a bench binary
# bench/bin/$NEW (default p4j-el) against the base bench/bin/p4j-r7c, as parallel jobs. Every step waits for the
# quiet-window log to end in " end ". One log per step in probes-el/logs/ (prefix $TAG, default final).
#   bash probes-el/proofs_el.sh [JOB...]   JOB: tests builds frames diff difflite tsan review el (default: all)
#   tests     build.sh equiv suite ttest heap damage walk1; model/test.sh; build.sh cli (CLI_NAMES=el) and its machine
#             code against bench/bin/$NEW (textcmp), every function against p4j-r7c (fncmp_el.sh)
#   builds    panel_builds.sh: p4j-el against -scalar, -x86, -x86-scalar
#   frames    panel_cmp.sh p4j-r7c -> $NEW, policies 7-12, threads 1 2 4 8 16 (levels-speed files.tsv)
#   diff      eldiff.py diffgen:0-400 vgen (policies 7-12, threads 1 and 4)
#   difflite  eldiff.py r6fix:tune held oos ho, xgen, hostgen (lane GT's guard inputs; policies 7-12, threads 1, 4)
#             (DPOL: other policies; lane EL ran 8 9 10 12 on a machine at load 30-40: the encoders of 7 and 11 are
#             the base's instruction for instruction, fncmp)
#   tsan      tsan_el.sh (the encoder under ThreadSanitizer at 2, 4 and 8 threads)
#   review    claude/p4j-r7-review's verify.sh BASE_TREE guard sa sabig ring, fuzz ts lanes compact default big;
#             BASE_TREE = claude/p4j-r7c (ef762266), round 8's base
#   el        lane EL's own: elcyc streams of the base pjm.c and HEAD's, 33 strings + 40 deepgen strings, every preset,
#             in the normal build and in the -DPJM_EL_MAXD=9 test build (fast trees deeper than 9 take seg_run())
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/el/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/el/bwt
L=$H/probes-el/logs
NEW=${NEW:-p4j-el}
TAG=${TAG:-final}
FILES=$V/levels-speed-20261216/files.tsv
BASEREV=ef762266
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
basetree() { [ -d $S/basetree/research/native59/phase4j ] || { mkdir -p $S/basetree && git -C "$W" archive $BASEREV research/native59 src tests/independence | tar -x -C $S/basetree; }; }
job_tests() {
  for t in equiv suite ttest heap damage walk1; do step "$L/$TAG-$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/$TAG-model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/$TAG-cli.log" env CLI_NAMES=el nice -n 10 bash "$H/build.sh" cli
  step "$L/$TAG-cli-text.log" sh -c "TMPDIR='$S' sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-el' '$B/$NEW'; shasum -a 256 '$W/build/p4j/p4j-el' '$B/$NEW'"
  step "$L/$TAG-fncmp.log" sh -c "otool -tv '$B/p4j-r7c' | grep -E '^_[A-Za-z0-9_.]+:\$' | sed -e 's/^_//' -e 's/:\$//' | TMPDIR='$S' xargs sh '$H/probes-el/fncmp_el.sh' '$B/p4j-r7c' '$B/$NEW'; true"
}
job_builds() {
  step "$L/$TAG-panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-el" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-el-scalar" "$W/build/p4j/p4j-el-x86" "$W/build/p4j/p4j-el-x86-scalar"
}
job_frames() {
  step "$L/$TAG-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 4 8 16" sh "$H/panel_cmp.sh" "$B/p4j-r7c" "$B/$NEW" "$S/pc" "$FILES"
}
job_diff()     { step "$L/$TAG-eldiff.log" env NEW=$NEW JOBS=${DJOBS:-1} TMP=$S/diff python3 -I "$H/probes-el/eldiff.py" "$L/$TAG-eldiff.tsv" diffgen:0-400 vgen; }
job_difflite() { step "$L/$TAG-eldiff-sets.log" env NEW=$NEW JOBS=${DJOBS:-1} POLICIES="${DPOL:-7 8 9 10 11 12}" TMP=$S/difflite python3 -I "$H/probes-el/eldiff.py" "$L/$TAG-eldiff-sets.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen hostgen; }
job_tsan()     { step "$L/$TAG-tsan.log" env TMP_T=$S/tsan sh "$H/probes-el/tsan_el.sh" "$L/$TAG-tsan.out"; }
job_review() {
  basetree
  local R=$S/mytree
  rm -rf $R; mkdir -p $R
  git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C $R
  git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C $R
  local RP=$R/research/native59/phase4j BP=$S/basetree/research/native59/phase4j
  for t in guard sa sabig ring; do step "$L/$TAG-review-$t.log" env OUT=$S/r7review sh "$RP/verify-r7-review/verify.sh" "$BP" $t; done
  for v in ts lanes compact default big; do step "$L/$TAG-review-fuzz-$v.log" sh "$RP/verify-r7-review/fuzz.sh" "$BP" $v; done
}
job_el() {
  basetree
  local E=$S/elbytes; mkdir -p $E
  step "$L/$TAG-elbytes.log" bash -c "
    set -e
    sh '$H/probes-el/mkel.sh' '$S/basetree/research/native59/phase4j/model/pjm.c' '$E/el-base'
    sh '$H/probes-el/mkel.sh' '$H/model/pjm.c' '$E/el-new'
    sh '$H/probes-el/mkel.sh' '$H/model/pjm.c' '$E/el-md9' -DPJM_EL_MAXD=9
    [ -d '$E/deep' ] || python3 -I '$H/probes-el/deepgen.py' '$E/deep' 40 300000
    bad=0
    for p in lite mix fast strong; do
      for b in base new md9; do rm -rf '$E/o-'\$b; mkdir -p '$E/o-'\$b; '$E/el-'\$b -p \$p -r 1 -v -o '$E/o-'\$b '$E'/deep/*.bin '$BWT'/*.b[0-9] > /dev/null; done
      for b in new md9; do d=0; t=0; for f in '$E'/o-base/*.pjm; do t=\$((t+1)); cmp -s \$f '$E/o-'\$b/\$(basename \$f) || d=\$((d+1)); done; echo \"\$p \$b differing \$d of \$t\"; bad=\$((bad+d)); done
    done
    echo \"ELBYTES DONE differing=\$bad\"; [ \$bad = 0 ]"
}
jobs=${*:-tests builds frames diff difflite tsan review el}
{ echo "jobs: $jobs"; git -C "$W" rev-parse HEAD; git -C "$W" status --short; } >> "$L/$TAG-proofs-head.txt"
# SERIAL=1: the jobs one after another (a shared machine: lane EL runs two such streams at once, BRIEF's -j2)
if [ "${SERIAL:-0}" = 1 ]; then
  for j in $jobs; do job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/$TAG-proofs.log"; done
else
  for j in $jobs; do ( job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/$TAG-proofs.log" ) & done
  wait
fi
echo "PROOFS DONE $(date -u +%FT%TZ) ($jobs)" >> "$L/$TAG-proofs.log"
