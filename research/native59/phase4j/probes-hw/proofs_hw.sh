#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): new file, not Codex code (after probes-r8/proofs_r8.sh and probes-dc/proofs_dc.sh). The
# base proofs of ROUND9.md section 3.0 and lane HW's own checks, on this tree (HEAD) and the bench binary
# bench/bin/p4j-hw, against bench/bin/p4j-r8 (claude/p4j-r8 8e55f739). Runs under bench/locks/proof-suite.lock (mkdir
# mutex with an owner file; waits while another lane holds it, a lock older than 90 minutes is stale) as at most three
# parallel chains of steps (ROUND9.md: at most 3 jobs). Every step waits for the quiet-window log to end in " end " and
# for bench/locks/quiet-request to be absent. One log per step in probes-hw/logs/.
#   bash probes-hw/proofs_hw.sh [CHAIN...]      chains: one two three (default all three, in parallel)
#   one    build.sh equiv suite ttest heap damage; model/test.sh (13 steps); build.sh cli CLI_NAMES=hw and its text
#          against bench/bin/p4j-hw; panel_builds -scalar -x86 -x86-scalar; fncmp of every function against p4j-r8
#   two    panel_cmp p4j-r8 -> p4j-hw, policies 7-12, threads 1 and 4 (360 cases); verify-r7f's fdiff7.py (scratch
#          copy) NEW p4j-hw BASE p4j-r8: diffgen 0-399, vgen, oos, own6, own7, host; R6FIX's tune/held/oos/ho, xgen
#   three  lane GT's gtdiff.py (446 guard inputs); lane D1/DC's links checks (pjtest_links, lcpanel at 1 and 4 threads,
#          linkdiff), DW's walkdiff -O2, DC's deep.sh; BF_CHECK over the panel; the R7 review tests
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
O=$V/native-perf-20261217
B=$O/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/hw/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
VF=/private/tmp/claude-501/s/022577916842/scratchpad/r8/vf/research/native59/phase4j/verify-r7f/fdiff7.py
L=$H/probes-hw/logs/proofs
FILES=$V/levels-speed-20261216/files.tsv
NEW=$B/p4j-hw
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
  step "$L/cli.log" env CLI_NAMES=hw nice -n 10 bash "$H/build.sh" cli
  step "$L/cli-text.log" sh -c "TMPDIR='$S' sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-hw' '$NEW'; shasum -a 256 '$W/build/p4j/p4j-hw' '$NEW'"
  step "$L/panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-hw" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-hw-scalar" "$W/build/p4j/p4j-hw-x86" "$W/build/p4j/p4j-hw-x86-scalar"
  step "$L/fncmp-all.log" python3 -I "$H/probes-r7/fncmp_np.py" "$BASE" "$NEW"
}
chain_two() {
  step "$L/panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$H/panel_cmp.sh" "$BASE" "$NEW" "$S/pc" "$FILES"
  step "$L/fd-sets.log" env NEW=$NEW BASE=$BASE TMP=$S/fd ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
  step "$L/fd-r6fix.log" env NEW=$NEW BASE=$BASE TMP=$S/fd6 ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-r6fix.tsv" r6fix:tune r6fix:held r6fix:oos r6fix:ho xgen
}
chain_three() {
  basetree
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
  for t in guard sa sabig ring encheap; do step "$L/review-$t.log" env OUT=$S/r7review sh "$RP/verify-r7-review/verify.sh" "$BP" $t; done
  for v in ts lanes compact default big; do step "$L/review-fuzz-$v.log" env OUT=$S/r7review sh "$RP/verify-r7-review/fuzz.sh" "$BP" $v; done
}
# the proof-suite lock
while ! mkdir "$LOCK" 2>/dev/null; do
  age=$(( $(date +%s) - $(stat -f %m "$LOCK") ))
  if [ $age -gt 5400 ]; then echo "stale proof-suite.lock removed by lane HW $(date -u +%FT%TZ): $(cat "$LOCK/owner" 2>/dev/null)" >> "$L/summary.txt"; rm -rf "$LOCK"; continue; fi
  sleep 120
done
echo "HW $(date -u +%FT%TZ) proofs_hw.sh (3 jobs)" > "$LOCK/owner"
trap 'rm -rf "$LOCK"' EXIT
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
chains=${*:-one two three}
for c in $chains; do ( chain_$c; echo "CHAIN $c DONE $(date -u +%FT%TZ)" >> "$L/summary.txt" ) & done
wait
echo "PROOFS DONE $(date -u +%FT%TZ) ($chains)" >> "$L/summary.txt"
