#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): new file, not Codex code (after probes-r7/proofs_r7.sh and probes-r7c/proofs_r7c.sh).
# Lane IL's proofs (plan/ROUND8.md lane IL "Proofs" and section 3.0's base proofs) on the committed tree (HEAD) and the
# bench binary bench/bin/p4j-il, against the base bench/bin/p4j-r7c (claude/p4j-r7c ef762266). Every step waits for
# the quiet-window log to end in " end ". One log per step in probes-il/logs/.
#   bash probes-il/proofs_il.sh [JOB...]   JOB: tests diff gt frames vab review peaks (default: all but peaks)
#   tests   build.sh equiv suite ttest heap damage; model/test.sh; build.sh cli (CLI_NAMES=il) and its text against
#           bench/bin/p4j-il; panel_builds (-scalar, -x86, -x86-scalar)
#   diff    probes-r7/r7diff.py with NEW=p4j-il: diffgen 0-399 and R4G-verify's vgen at policies 7-12, threads 1 and 4
#           (r7diff's REF is p4j-r6fix: its frames equal p4j-r7c's, every lane since being same-frames), then the
#           R6FIX sets oos ho held tune and verify:R6FIX's xgen (lite)
#   gt      lane GT's guard check on the guard sets (tune held oos ho x host) with NEW=p4j-il
#   frames  panel_cmp.sh p4j-r7c -> p4j-il, policies 7-12, threads 1 2 3 4 8 16 (levels-speed files.tsv)
#   vab     lane IL's sorter checks (probes-il/build.sh: lane V's vab.c, this sort.c against ef762266's sorter):
#           IL_CHECK names (IL_AMAX default and every level) on the 30 panel files at 1T; suffix arrays on the panel at
#           T = 1 2 3 4 8 16; the tiny build (K_MIN 64) with IL_CHECK at T = 2 3 4 8 16 (six files + generated kinds);
#           TSan 4T; ASan+UBSan 1T and 4T; lane K's sa_par / sa_par_tiny and lane N's ls_check (all, tiny) at 1 and 4T
#   review  the R7 review's tests (claude/p4j-r7-review verify-r7-review: guard sa sabig ring, fuzz ts lanes compact
#           default big) on this tree against the base tree ef762266
#   peaks   encoder per-file peaks (lane M1's mem.py; max of 3; 1T and 4T; policies 7-12; 30 files) p4j-r7c vs p4j-il
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/il/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
L=$H/probes-il/logs
FILES=$V/levels-speed-20261216/files.tsv
PANEL=$(cat "$H/probes-e1/panel.txt")
SIX=$(cat "$H/probes-il/six.txt")
IB=$W/build/p4j/il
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
basetree() { [ -d $S/basetree/research/native59/phase4j ] || { mkdir -p $S/basetree && git -C "$W" archive ef762266 research/native59 src tests/independence | tar -x -C $S/basetree; }; }
vabrun() { # BIN T FILES...: vab check, its own exit status
  local b=$1 t=$2; shift 2
  echo "== $(basename $b) T=$t"; nice -n 10 "$b" check "$t" "$@" > "$S/vab.$$.$t.out" 2>&1; local r=$?
  tail -n 1 "$S/vab.$$.$t.out"; echo "rc=$r"; rm -f "$S/vab.$$.$t.out"; return $r
}
job_tests() {
  for t in equiv suite ttest heap damage; do step "$L/final-$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/final-model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/final-cli.log" env CLI_NAMES=il nice -n 10 bash "$H/build.sh" cli
  step "$L/final-cli-text.log" sh -c "sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-il' '$B/p4j-il'; shasum -a 256 '$W/build/p4j/p4j-il' '$B/p4j-il'"
  step "$L/final-panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-il" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-il-scalar" "$W/build/p4j/p4j-il-x86" "$W/build/p4j/p4j-il-x86-scalar"
}
job_diff() {
  step "$L/final-ildiff.log" env NEW=p4j-il JOBS=2 TMP=$S/diff python3 -I "$H/probes-r7/r7diff.py" "$L/final-ildiff.tsv" diffgen:0-400 vgen
  step "$L/final-ildiff-lite.log" env NEW=p4j-il JOBS=2 TMP=$S/difflite python3 -I "$H/probes-r7/r7diff.py" "$L/final-ildiff-lite.tsv" r6fix:oos r6fix:ho r6fix:held r6fix:tune xgen
}
job_gt() {
  step "$L/gt-build.log" sh "$H/probes-r6fix/build_probe.sh" probes-gt/gtcheck.c "$S/gtcheck"
  step "$L/gt-gtdiff.log" env NEW=$B/p4j-il PROBE=$S/gtcheck JOBS=2 TMP=$S/gtdiff python3 -I "$H/probes-gt/gtdiff.py" "$L/gt-gtdiff.tsv" tune held oos ho x host
}
job_frames() {
  step "$L/final-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 3 4 8 16" sh "$H/panel_cmp.sh" "$B/p4j-r7c" "$B/p4j-il" "$S/pc" "$FILES"
}
vab_all() {
  local r=0
  nice -n 10 sh "$H/probes-il/build.sh" vab vab_tiny vab_tsan vab_asan vab_asan1 || return 1
  SA_FLAGS=-DIL_AMAX=1073741824 nice -n 10 sh "$H/probes-il/build.sh" vab_ilc && mv "$IB/vab_ilc" "$IB/vab_ilc_all" || return 1
  nice -n 10 sh "$H/probes-il/build.sh" vab_ilc vab_ilc_tiny || return 1
  vabrun "$IB/vab_ilc" 1 $PANEL || r=1
  vabrun "$IB/vab_ilc_all" 1 $PANEL || r=1
  for t in 1 2 3 4 8 16; do vabrun "$IB/vab" $t $PANEL || r=1; done
  for t in 2 3 4 8 16; do SB_CAP=4194304 vabrun "$IB/vab_ilc_tiny" $t $SIX || r=1; done
  SB_CAP=4194304 vabrun "$IB/vab_tsan" 4 $SIX || r=1
  SB_CAP=4194304 vabrun "$IB/vab_asan" 1 $SIX || r=1
  SB_CAP=4194304 vabrun "$IB/vab_asan" 4 $SIX || r=1
  SB_CAP=8388608 vabrun "$IB/vab_asan1" 1 $SIX || r=1
  return $r
}
kn_all() {
  local r=0 d=$W/build/p4j
  nice -n 10 sh "$H/probes-k/build.sh" sa_par sa_par_tiny || return 1
  nice -n 10 sh "$H/probes-n/build.sh" ls_check ls_check_all ls_check_tiny || return 1
  for t in 1 4; do
    for b in sa_par sa_par_tiny; do echo "== $b T=$t"; nice -n 10 "$d/$b" check $t $SIX > "$S/kn.out" 2>&1; x=$?; tail -n 2 "$S/kn.out"; echo "rc=$x"; [ $x = 0 ] || r=1; done
    for b in ls_check ls_check_all ls_check_tiny; do echo "== $b T=$t"; nice -n 10 "$d/$b" $t $SIX > "$S/kn.out" 2>&1; x=$?; tail -n 2 "$S/kn.out"; echo "rc=$x"; [ $x = 0 ] || r=1; done
  done
  return $r
}
job_vab() {
  step "$L/final-vab.log" vab_all
  step "$L/final-kn.log" kn_all
}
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
job_peaks() {
  step "$L/final-encpeaks.log" env TMP_M1=$S/mem python3 -I "$H/probes-m1/mem.py" "$L/final-encpeaks.tsv" 3 1,4 \
      7,8,9,10,11,12 def "$B/p4j-r7c,$B/p4j-il" $(cut -f4 "$FILES")
}
jobs=${*:-tests diff gt frames vab review}
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
for j in $jobs; do ( job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/proofs.log" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($jobs)" >> "$L/proofs.log"
