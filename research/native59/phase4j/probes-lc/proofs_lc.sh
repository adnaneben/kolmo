#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LC): new file, not Codex code (probes-r9/proofs_r9.sh and probes-el/proofs_el.sh for lane LC).
# ROUND10.md section 3.0's base proofs and lane LC's own, on this tree (HEAD) and the bench binary bench/bin/p4j-lc,
# against bench/bin/p4j-r9 (claude/p4j-r9 895f715b, the base). Runs under bench/locks/proof-suite.lock (mkdir mutex
# with an owner file; waits while another lane holds it; a lock older than 90 minutes is stale) as at most three
# parallel chains. Every step waits for the quiet-window log to end in " end " and for bench/locks/quiet-request to be
# absent. One log per step in probes-lc/logs/proofs/; summary.txt has every step's rc.
#   bash probes-lc/proofs_lc.sh [CHAIN...]      chains: one two three (default all three, in parallel)
#   one    build.sh equiv suite ttest heap damage; model/test.sh; build.sh cli CLI_NAMES=lc and its text against
#          bench/bin/p4j-lc; panel_builds -scalar -x86 -x86-scalar; fncmp of every function against p4j-r9;
#          verify-r7f's fdiff7.py (scratch copy) NEW p4j-lc BASE p4j-r9: diffgen 0-399, vgen, oos, own6, own7, host
#   two    the same fdiff7.py on R6FIX's tune/held/oos/ho, xgen
#   three  panel_cmp p4j-r9 -> p4j-lc, policies 7-12, threads 1 2 3 4 8 16; TSan on the encoder at 2, 4, 8 threads
#          (probes-el/tsan_el.sh); lane GT's gtdiff.py (446 guard inputs); BF_CHECK over the panel; the R7 review tests
#          (verify-r7-review from claude/p4j-r7-review with R9's fix for R8+ base trees); lane LC's own: the coder
#          equivalence (lcreplay -t, three seeds), the identity (lcid), lane EL's stream set (elcyc streams of the base
#          pjm.c and HEAD's: 33 strings + 40 deepgen strings, lite mix fast strong, normal build and -DPJM_EL_MAXD=9,
#          plus -DPJM_EL_FAST=1 (fast through the EncL coder))
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
O=$V/native-perf-20261217
B=$O/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/lc/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/lc/bwt
VF=/private/tmp/claude-501/s/022577916842/scratchpad/lc/vf/research/native59/phase4j/verify-r7f/fdiff7.py
L=$H/probes-lc/logs/proofs
FILES=$V/levels-speed-20261216/files.tsv
NEW=$B/p4j-lc
BASE=$B/p4j-r9
BASEREV=895f715b
LOCK=$O/bench/locks/proof-suite.lock
export DAMAGE_FILES="$V/impact/corpus/dev-small/xml__silesia-xml-1m $V/impact/corpus/dev/audio__esc50-1-100032 $V/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf"
mkdir -p "$S" "$L"
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || [ -e "$O/bench/locks/quiet-request" ]; do sleep 120; done; }
ld() { sysctl -n vm.loadavg; }
step() { # LOG CMD...: one step, its exit status and times in its log
  local log=$1; shift; qw
  echo "start $(date -u +%FT%TZ) load $(ld): $*" > "$log"
  "$@" >> "$log" 2>&1; local rc=$?
  echo "rc=$rc end $(date -u +%FT%TZ) load $(ld)" >> "$log"
  echo "$(basename "$log" .log) rc=$rc $(date -u +%FT%TZ)" >> "$L/summary.txt"
}
basetree() { [ -d "$S/basetree/research/native59/phase4j" ] || { mkdir -p "$S/basetree" && git -C "$W" archive $BASEREV research/native59 src tests/independence | tar -x -C "$S/basetree"; }; }
chain_one() {
  for t in equiv suite ttest heap damage; do step "$L/$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/cli.log" env CLI_NAMES=lc nice -n 10 bash "$H/build.sh" cli
  step "$L/cli-text.log" sh -c "TMPDIR='$S' sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-lc' '$NEW'; shasum -a 256 '$W/build/p4j/p4j-lc' '$NEW'"
  step "$L/panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-lc" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-lc-scalar" "$W/build/p4j/p4j-lc-x86" "$W/build/p4j/p4j-lc-x86-scalar"
  step "$L/fncmp-all.log" python3 -I "$H/probes-r7/fncmp_np.py" "$BASE" "$NEW"
  step "$L/fd-sets.log" env NEW=$NEW BASE=$BASE TMP=$S/fd ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
}
chain_two() {
  step "$L/fd-r6fix.log" env NEW=$NEW BASE=$BASE TMP=$S/fd6 ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen
}
chain_three() {
  basetree
  step "$L/panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 3 4 8 16" sh "$H/panel_cmp.sh" "$BASE" "$NEW" "$S/pc" "$FILES"
  step "$L/tsan.log" env TMP_T=$S/tsan sh "$H/probes-el/tsan_el.sh" "$L/tsan.out"
  step "$L/gt-build.log" sh "$H/probes-r6fix/build_probe.sh" probes-gt/gtcheck.c "$S/gtcheck"
  step "$L/gt-gtdiff.log" env NEW=$NEW PROBE=$S/gtcheck JOBS=1 TMP=$S/gtdiff python3 -I "$H/probes-gt/gtdiff.py" "$L/gt-gtdiff.tsv" tune held oos ho x host
  step "$L/bf-chk-build.log" nice -n 10 sh "$H/probes-bf/build.sh" cli-chk
  step "$L/bf-chk-panel.log" sh "$H/probes-bf/bfcheck.sh" "$BASE" "$S/bfchk" "$FILES"
  # lane LC's own
  step "$L/lc-equiv.log" sh -c "sh '$H/probes-lc/mkrep.sh' '$S/basetree/research/native59/phase4j/model/pjm.c' '$S/lcreplay' '$S' && for s in 1 2 3; do nice -n 10 '$S/lcreplay' -t \$s 6000 || exit 3; done"
  step "$L/lc-id.log" sh -c "cc -std=c11 -O2 -Wall -Wextra -Werror '$H/probes-lc/lcid.c' -o '$S/lcid' && nice -n 10 '$S/lcid'"
  local E=$S/elbytes; mkdir -p "$E"
  step "$L/lc-streams.log" bash -c "
    set -e
    sh '$H/probes-el/mkel.sh' '$S/basetree/research/native59/phase4j/model/pjm.c' '$E/el-base'
    sh '$H/probes-el/mkel.sh' '$H/model/pjm.c' '$E/el-new'
    sh '$H/probes-el/mkel.sh' '$H/model/pjm.c' '$E/el-md9' -DPJM_EL_MAXD=9
    sh '$H/probes-el/mkel.sh' '$H/model/pjm.c' '$E/el-elf' -DPJM_EL_FAST=1
    [ -d '$E/deep' ] || python3 -I '$H/probes-el/deepgen.py' '$E/deep' 40 300000
    bad=0
    for p in lite mix fast strong; do
      for b in base new md9 elf; do rm -rf '$E/o-'\$b; mkdir -p '$E/o-'\$b; nice -n 10 '$E/el-'\$b -p \$p -r 1 -v -o '$E/o-'\$b '$E'/deep/*.bin '$BWT'/*.b[0-9] > '$E/v-'\$b.txt; if grep -q ROUNDTRIP-FAILED '$E/v-'\$b.txt; then echo \"\$p \$b ROUNDTRIP-FAILED\"; bad=\$((bad+1)); fi; done
      for b in new md9 elf; do d=0; t=0; for f in '$E'/o-base/*.pjm; do t=\$((t+1)); cmp -s \$f '$E/o-'\$b/\$(basename \$f) || d=\$((d+1)); done; echo \"\$p \$b differing \$d of \$t\"; bad=\$((bad+d)); done
    done
    rm -rf '$E'/o-*
    echo \"LCSTREAMS DONE differing=\$bad\"; [ \$bad = 0 ]"
  local R=$S/mytree RP BP
  rm -rf "$R"; mkdir -p "$R"
  git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C "$R"
  git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C "$R"
  RP=$R/research/native59/phase4j; BP=$S/basetree/research/native59/phase4j
  # R9's fix of verify-r7-review/verify.sh for base trees from claude/p4j-r8 on (probes-r9/verify-r7-review-r8base.patch),
  # applied to the scratch copy only (the review branch is not this lane's).
  sed -i '' 's/-Db4_forward_col=base_b4_forward_col /-Db4_forward_col=base_b4_forward_col -Db4_forward_col_counted=base_b4_forward_col_counted /' "$RP/verify-r7-review/verify.sh"
  grep -q 'b4_forward_col_counted=base_b4_forward_col_counted' "$RP/verify-r7-review/verify.sh" || echo "verify.sh fix NOT applied" >> "$L/summary.txt"
  for t in guard sa sabig ring encheap; do step "$L/review-$t.log" env OUT=$S/r7review sh "$RP/verify-r7-review/verify.sh" "$BP" $t; done
  for v in ts lanes compact default big; do step "$L/review-fuzz-$v.log" env OUT=$S/r7review sh "$RP/verify-r7-review/fuzz.sh" "$BP" $v; done
}
# the proof-suite lock
while ! mkdir "$LOCK" 2>/dev/null; do
  age=$(( $(date +%s) - $(stat -f %m "$LOCK") ))
  if [ $age -gt 5400 ]; then echo "stale proof-suite.lock removed by lane LC $(date -u +%FT%TZ): $(cat "$LOCK/owner" 2>/dev/null)" >> "$L/summary.txt"; rm -rf "$LOCK"; continue; fi
  sleep 120
done
echo "LC $(date -u +%FT%TZ) proofs_lc.sh (3 jobs)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
chains=${*:-one two three}
for c in $chains; do ( chain_$c; echo "CHAIN $c DONE $(date -u +%FT%TZ)" >> "$L/summary.txt" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($chains)" >> "$L/summary.txt"
