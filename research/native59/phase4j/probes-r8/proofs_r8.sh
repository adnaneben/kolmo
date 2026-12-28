#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code (after probes-r7/proofs_r7.sh and the round-8 lanes' proofs
# scripts). The checks after each merge (ROUND8.md section 5) and the base proofs of section 3.0 on the integrated
# tree (HEAD) and the bench binary bench/bin/p4j-r8, against the base bench/bin/p4j-r7c (claude/p4j-r7c ef762266), as
# parallel jobs after the stacking sessions. The lanes' code is disjoint by function (probes-r8/logs/hunkcmp.log: every
# merge applied the lane's hunk bodies exactly; fnsteps.log: each merge changed exactly its lane's functions, and
# sort_bytes, where IL's and BF's statements are both inlined), so the lane-specific checks run once on the final
# tree, and the frames of every stage binary are checked against p4j-r7c.
# Every step waits for the quiet-window log to end in " end ". One log per step in probes-r8/logs/.
#   bash probes-r8/proofs_r8.sh [JOB...]
#   tests   build.sh equiv suite ttest heap damage walk1; model/test.sh; build.sh cli (CLI_NAMES=r8) and its text
#           against bench/bin/p4j-r8; panel_builds -scalar -x86 -x86-scalar; fncmp of every function against p4j-r7c
#   frames  panel_cmp p4j-r7c -> p4j-r8, policies 7-12, threads 1 2 3 4 8 16; the stage binaries s1 s2 s3 s4 at 1 and 4
#   diff    verify-r7f's fdiff7.py (scratch copy), NEW p4j-r8, BASE p4j-r7c (one-thread frame), encodes at 1 and 4
#           threads, decodes at 1 and 4: diffgen 0-399, vgen, oos, own6, own7, host, R6FIX's tune/held/oos/ho, xgen
#   gt      lane GT's gtdiff.py on its guard sets (guard decisions at 1-16 threads, frames at 1, 4, 16)
#   tsan    probes-r8/tsan_r8.sh (4, 8, 16 threads) and lane EN's vab_r7.sh (names, check 1-16, tiny, tsan, asan)
#   il      lane IL's vab (IL_CHECK, capped and every level; suffix arrays at 1-16 threads; tiny IL_CHECK at 2-16; TSan;
#           ASan+UBSan) and lane K's / N's sa_par / ls_check
#   bf      lane BF's BF_CHECK command line over the panel (bfcheck.sh) and over the differential sets (fdiff7.py with
#           NEW = the BF_CHECK build); vab_bf (column, rows and counts) at -O3 and under ASan+UBSan / TSan
#   el      lane EL's stream comparison (lite/mix/fast/strong on 33 block-sorted strings + 40 deep skewed inputs, normal
#           and PJM_EL_MAXD=9 builds, base pjm.c against this pjm.c)
#   dc      lane DC's links checks (pjtest_links, lcpanel at 1 and 4 threads, linkdiff), DW's walkdiff, the deep tree
#   review  the R7 review's tests (claude/p4j-r7-review verify-r7-review: guard sa sabig ring encheap; fuzz ts lanes
#           compact default big) on this tree against the base tree ef762266
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r8/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
VF=/private/tmp/claude-501/s/022577916842/scratchpad/r8/vf/research/native59/phase4j/verify-r7f/fdiff7.py
L=$H/probes-r8/logs
FILES=$V/levels-speed-20261216/files.tsv
PANEL=$(cat "$H/probes-e1/panel.txt")
C=$V/corpus
SIX="$C/webster $C/akiyo_cif.y4m $V/formats/weights/corpus/dev/real_devstral_vblk0.gguf $C/SRR835775.fastq $V/formats/sqlite/corpus/dev/owid_co2.db $V/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf"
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
job_tests() {
  for t in equiv suite ttest heap damage walk1; do step "$L/final-$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/final-model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/final-cli.log" env CLI_NAMES=r8 nice -n 10 bash "$H/build.sh" cli
  step "$L/final-cli-text.log" sh -c "TMPDIR='$S' sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-r8' '$B/p4j-r8'; shasum -a 256 '$W/build/p4j/p4j-r8' '$B/p4j-r8'"
  step "$L/final-panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-r8" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-r8-scalar" "$W/build/p4j/p4j-r8-x86" "$W/build/p4j/p4j-r8-x86-scalar"
  step "$L/final-fncmp-all.log" python3 -I "$H/probes-r7/fncmp_np.py" "$B/p4j-r7c" "$B/p4j-r8"
}
job_frames() {
  step "$L/final-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 3 4 8 16" sh "$H/panel_cmp.sh" "$B/p4j-r7c" "$B/p4j-r8" "$S/pc" "$FILES"
  for s in s1 s2 s3 s4; do
    step "$L/$s-panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$H/panel_cmp.sh" "$B/p4j-r7c" "$B/p4j-r8-$s" "$S/pc" "$FILES"
  done
}
job_diff() {
  step "$L/final-fd-sets.log" env NEW=$B/p4j-r8 BASE=$B/p4j-r7c TMP=$S/fd ENC="1 4" DEC="1 4" JOBS=2 \
      python3 -I "$VF" "$L/final-fd-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
  step "$L/final-fd-r6fix.log" env NEW=$B/p4j-r8 BASE=$B/p4j-r7c TMP=$S/fd6 ENC="1 4" DEC="1 4" JOBS=2 \
      python3 -I "$VF" "$L/final-fd-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen
}
job_gt() {
  step "$L/gt-build.log" sh "$H/probes-r6fix/build_probe.sh" probes-gt/gtcheck.c "$S/gtcheck"
  step "$L/gt-gtdiff.log" env NEW=$B/p4j-r8 PROBE=$S/gtcheck JOBS=2 TMP=$S/gtdiff python3 -I "$H/probes-gt/gtdiff.py" "$L/gt-gtdiff.tsv" tune held oos ho x host
}
job_tsan() {
  step "$L/final-tsan.log" env TMP_T=$S/tsan sh "$H/probes-r8/tsan_r8.sh" "$L/final-tsan.out"
  step "$L/final-vab-en.log" sh "$H/probes-r7/vab_r7.sh" "$L/vab-en"
}
vabrun() { # BIN T FILE...: one vab check run, its last lines and status
  local b=$1 t=$2; shift 2
  echo "== $(basename "$b") T=$t SB_CAP=${SB_CAP:-default}"
  nice -n 10 "$b" check "$t" "$@" > "$S/vab.out" 2>&1; local x=$?
  tail -n 1 "$S/vab.out"; echo "rc=$x"; return $x
}
vab_il() { # lane IL's vab_all (probes-il/proofs_il.sh) on this tree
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
kn_all() { # lane IL's kn_all: lane K's sa_par and lane N's ls_check at 1 and 4 threads
  local r=0 d=$W/build/p4j
  nice -n 10 sh "$H/probes-k/build.sh" sa_par sa_par_tiny || return 1
  nice -n 10 sh "$H/probes-n/build.sh" ls_check ls_check_all ls_check_tiny || return 1
  for t in 1 4; do
    for b in sa_par sa_par_tiny; do echo "== $b T=$t"; nice -n 10 "$d/$b" check $t $SIX > "$S/kn.out" 2>&1; x=$?; tail -n 2 "$S/kn.out"; echo "rc=$x"; [ $x = 0 ] || r=1; done
    for b in ls_check ls_check_all ls_check_tiny; do echo "== $b T=$t"; nice -n 10 "$d/$b" $t $SIX > "$S/kn.out" 2>&1; x=$?; tail -n 2 "$S/kn.out"; echo "rc=$x"; [ $x = 0 ] || r=1; done
  done
  return $r
}
job_il() {
  step "$L/il-vab.log" vab_il
  step "$L/il-kn.log" kn_all
}
job_bf() {
  step "$L/bf-chk-build.log" nice -n 10 sh "$H/probes-bf/build.sh" cli-chk
  step "$L/bf-chk-panel.log" sh "$H/probes-bf/bfcheck.sh" "$B/p4j-r7c" "$S/bfchk" "$FILES"
  step "$L/bf-chk-sets.log" env NEW=$W/build/p4j/bf/p4j-bf-chk BASE=$B/p4j-r7c TMP=$S/fdc ENC="1 4" DEC="1" JOBS=2 \
      python3 -I "$VF" "$L/bf-chk-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
  step "$L/bf-chk-r6fix.log" env NEW=$W/build/p4j/bf/p4j-bf-chk BASE=$B/p4j-r7c TMP=$S/fdc6 ENC="1 4" DEC="1" JOBS=2 POLICIES=8 \
      python3 -I "$VF" "$L/bf-chk-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen
  step "$L/bf-vab.log" sh -c "nice -n 10 sh '$H/probes-bf/build.sh' vab_bf vab_bf_san vab_bf_tsan && d='$W/build/p4j/bf' && \
      nice -n 10 \"\$d/vab_bf\" $SIX && VAB_THREADS='1 4' nice -n 10 \"\$d/vab_bf_san\" quick && VAB_THREADS=4 nice -n 10 \"\$d/vab_bf_tsan\" quick"
}
job_el() {
  basetree
  local E=$S/elbytes; mkdir -p $E
  step "$L/el-elbytes.log" bash -c "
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
job_dc() {
  basetree
  step "$L/dc-pjlinks.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' pjtest '$S/pjt' && sh '$H/probes-d1/pjtest_links.sh' '$S/pjt' '$BWT' '$S/pjlinks'; r=\$?; for f in '$S'/pjlinks/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/dc-lcpanel.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' linkcli '$S/linkcli' && sh '$H/probes-d1/lcpanel.sh' '$S/linkcli' && THREADS=4 sh '$H/probes-d1/lcpanel.sh' '$S/linkcli'"
  step "$L/dc-linkdiff.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' linkdiff '$S/linkdiff' && nice -n 10 '$S/linkdiff'"
  step "$L/dc-walkdiff.log" sh -c "sh '$H/probes-dw/build.sh' walkdiff-o2 -O2 && nice -n 10 '$W/build/p4j-dw/walkdiff-o2'"
  step "$L/dc-deep.log" sh "$H/probes-dc/deep.sh" "$S/basetree/research/native59/phase4j/model/pjm.c" "$S/deep"
}
job_review() {
  basetree
  local R=$S/mytree
  rm -rf $R; mkdir -p $R
  git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C $R
  git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C $R
  local RP=$R/research/native59/phase4j BP=$S/basetree/research/native59/phase4j
  for t in guard sa sabig ring encheap; do step "$L/review-$t.log" env OUT=$S/r7review sh "$RP/verify-r7-review/verify.sh" "$BP" $t; done
  for v in ts lanes compact default big; do step "$L/review-fuzz-$v.log" env OUT=$S/r7review sh "$RP/verify-r7-review/fuzz.sh" "$BP" $v; done
}
jobs=${*:-tests frames diff gt tsan il bf el dc review}
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
for j in $jobs; do ( job_$j; echo "JOB $j DONE $(date -u +%FT%TZ)" >> "$L/proofs.log" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($jobs)" >> "$L/proofs.log"
