#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code (probes-hw/proofs_hw.sh and probes-r8/proofs_r8.sh for round 9).
# The proofs of the round-9 integration (ROUND9.md section 3.0's base proofs, section 5 and the round's task): on this
# tree (HEAD) and the bench binary bench/bin/p4j-r9, against bench/bin/p4j-r8 (claude/p4j-r8 8e55f739, the base tree).
# Runs under bench/locks/proof-suite.lock (mkdir mutex with an owner file; waits while another lane holds it; a lock
# older than 90 minutes is stale) as at most three parallel chains (ROUND9.md: at most 3 jobs; R8's ten reached load
# 39). Every step waits for the quiet-window log to end in " end " and for bench/locks/quiet-request to be absent.
# One log per step in probes-r9/logs/proofs/; summary.txt has every step's rc.
#   bash probes-r9/proofs_r9.sh [CHAIN...]      chains: one two three (default all three, in parallel)
#   (chains balanced by lane HW's step times: fd-r6fix alone took 2.6 h, fd-sets 1.5 h, walkdiff 45 min)
#   one    build.sh equiv suite ttest heap damage; model/test.sh; build.sh cli CLI_NAMES=r9 and its text against
#          bench/bin/p4j-r9; panel_builds -scalar -x86 -x86-scalar; fncmp of every function against p4j-r8;
#          verify-r7f's fdiff7.py (scratch copy) NEW p4j-r9 BASE p4j-r8: diffgen 0-399, vgen, oos, own6, own7, host
#   two    the same fdiff7.py on R6FIX's tune/held/oos/ho, xgen; old frames (p4j-r4g, p4j-sf) decoded by p4j-r9 at
#          1-16 threads (probes-r9/olddec.sh)
#   three  panel_cmp p4j-r8 -> p4j-r9, policies 7-12, threads 1 2 3 4 8 16 (1,080 cases: frames identical, both
#          decoders exact at each thread count); TSan at 4, 8 and 16 threads (probes-r9/tsan_r9.sh); lane GT's gtdiff.py (446 guard inputs); lane D1/DC's links checks (pjtest_links, lcpanel 1T/4T, linkdiff),
#          DW's walkdiff -O2, DC's deep.sh (probes-dc/deeppatch.py fixed by R9 for R8+ base trees); BF_CHECK over the
#          panel; the R7 review tests (verify-r7-review/verify.sh from claude/p4j-r7-review, with R9's fix for R8+
#          base trees: lane BF's b4_forward_col_counted is renamed in the base sort.o too)
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
O=$V/native-perf-20261217
B=$O/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/r9/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
VF=/private/tmp/claude-501/s/022577916842/scratchpad/r8/vf/research/native59/phase4j/verify-r7f/fdiff7.py
L=$H/probes-r9/logs/proofs
FILES=$V/levels-speed-20261216/files.tsv
NEW=$B/p4j-r9
BASE=$B/p4j-r8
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
basetree() { [ -d "$S/basetree/research/native59/phase4j" ] || { mkdir -p "$S/basetree" && git -C "$W" archive 8e55f739 research/native59 src tests/independence | tar -x -C "$S/basetree"; }; }
chain_one() {
  for t in equiv suite ttest heap damage; do step "$L/$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/cli.log" env CLI_NAMES=r9 nice -n 10 bash "$H/build.sh" cli
  step "$L/cli-text.log" sh -c "TMPDIR='$S' sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-r9' '$NEW'; shasum -a 256 '$W/build/p4j/p4j-r9' '$NEW'"
  step "$L/panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-r9" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-r9-scalar" "$W/build/p4j/p4j-r9-x86" "$W/build/p4j/p4j-r9-x86-scalar"
  step "$L/fncmp-all.log" python3 -I "$H/probes-r7/fncmp_np.py" "$BASE" "$NEW"
  step "$L/fd-sets.log" env NEW=$NEW BASE=$BASE TMP=$S/fd ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
}
chain_two() {
  step "$L/fd-r6fix.log" env NEW=$NEW BASE=$BASE TMP=$S/fd6 ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen
  step "$L/olddec.log" sh "$H/probes-r9/olddec.sh" "$NEW" "$S/olddec" "$FILES" "$B/p4j-r4g" "$B/p4j-sf"
}
chain_three() {
  basetree
  step "$L/panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 3 4 8 16" sh "$H/panel_cmp.sh" "$BASE" "$NEW" "$S/pc" "$FILES"
  step "$L/tsan.log" env TMP_T=$S/tsan sh "$H/probes-r9/tsan_r9.sh" "$L/tsan.out"
  step "$L/gt-build.log" sh "$H/probes-r6fix/build_probe.sh" probes-gt/gtcheck.c "$S/gtcheck"
  step "$L/gt-gtdiff.log" env NEW=$NEW PROBE=$S/gtcheck JOBS=1 TMP=$S/gtdiff python3 -I "$H/probes-gt/gtdiff.py" "$L/gt-gtdiff.tsv" tune held oos ho x host
  step "$L/dc-pjlinks.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' pjtest '$S/pjt' && sh '$H/probes-d1/pjtest_links.sh' '$S/pjt' '$BWT' '$S/pjlinks'; r=\$?; for f in '$S'/pjlinks/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/dc-lcpanel.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' linkcli '$S/linkcli' && sh '$H/probes-d1/lcpanel.sh' '$S/linkcli' && THREADS=4 sh '$H/probes-d1/lcpanel.sh' '$S/linkcli'"
  step "$L/dc-linkdiff.log" sh -c "nice -n 10 sh '$H/probes-d1/build.sh' linkdiff '$S/linkdiff' && nice -n 10 '$S/linkdiff'"
  step "$L/dc-walkdiff.log" sh -c "nice -n 10 sh '$H/probes-dw/build.sh' walkdiff-o2 -O2 && nice -n 10 '$W/build/p4j-dw/walkdiff-o2'"
  step "$L/dc-deep.log" sh "$H/probes-dc/deep.sh" "$S/basetree/research/native59/phase4j/model/pjm.c" "$S/deep"
  step "$L/bf-chk-build.log" nice -n 10 sh "$H/probes-bf/build.sh" cli-chk
  step "$L/bf-chk-panel.log" sh "$H/probes-bf/bfcheck.sh" "$BASE" "$S/bfchk" "$FILES"
  local R=$S/mytree RP BP
  rm -rf "$R"; mkdir -p "$R"
  git -C "$W" archive HEAD research/native59 src tests/independence | tar -x -C "$R"
  git -C "$W" archive claude/p4j-r7-review research/native59/phase4j/verify-r7-review | tar -x -C "$R"
  RP=$R/research/native59/phase4j; BP=$S/basetree/research/native59/phase4j
  # R9's fix of verify-r7-review/verify.sh for base trees from claude/p4j-r8 on (lane HW's note): lane BF's new extern
  # b4_forward_col_counted() must be renamed in the base's sort.o like the other entry points, or the base sort.o and
  # this tree's sort.c both define it and the link fails. Applied to the scratch copy only (the review branch is not
  # this lane's); the change is kept as probes-r9/verify-r7-review-r8base.patch.
  sed -i '' 's/-Db4_forward_col=base_b4_forward_col /-Db4_forward_col=base_b4_forward_col -Db4_forward_col_counted=base_b4_forward_col_counted /' "$RP/verify-r7-review/verify.sh"
  grep -q 'b4_forward_col_counted=base_b4_forward_col_counted' "$RP/verify-r7-review/verify.sh" || echo "verify.sh fix NOT applied" >> "$L/summary.txt"
  for t in guard sa sabig ring encheap; do step "$L/review-$t.log" env OUT=$S/r7review sh "$RP/verify-r7-review/verify.sh" "$BP" $t; done
  for v in ts lanes compact default big; do step "$L/review-fuzz-$v.log" env OUT=$S/r7review sh "$RP/verify-r7-review/fuzz.sh" "$BP" $v; done
}
# the proof-suite lock
while ! mkdir "$LOCK" 2>/dev/null; do
  age=$(( $(date +%s) - $(stat -f %m "$LOCK") ))
  if [ $age -gt 5400 ]; then echo "stale proof-suite.lock removed by lane R9 $(date -u +%FT%TZ): $(cat "$LOCK/owner" 2>/dev/null)" >> "$L/summary.txt"; rm -rf "$LOCK"; continue; fi
  sleep 120
done
echo "R9 $(date -u +%FT%TZ) proofs_r9.sh (3 jobs)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
chains=${*:-one two three}
for c in $chains; do ( chain_$c; echo "CHAIN $c DONE $(date -u +%FT%TZ)" >> "$L/summary.txt" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($chains)" >> "$L/summary.txt"
