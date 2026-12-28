#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (lane M1): new file, not Codex code (probes-r10/proofs_r10.sh for lane M1). The proofs of lane M1 (SC's
# CRC state as a parameter) on this tree (HEAD) and bench/bin/p4j-r10m1, against bench/bin/p4j-r10 (claude/p4j-r10
# 3bd81304, lane SC's _Thread_local pointers): frames and whole KWB1 files must be byte-identical and every verdict the
# same. Runs under bench/locks/proof-suite.lock (mkdir mutex with an owner file; waits while another lane holds it; a
# lock older than 90 minutes is stale; its mtime is refreshed every 10 minutes) as five parallel chains, nice 10. Every
# step waits for the quiet-window log to end in " end " and for bench/locks/quiet-request to be absent (another lane's
# FINAL session). One log per step in probes-r10m1/logs/proofs/; summary.txt has every step's rc.
#   bash probes-r10m1/proofs_m1.sh [CHAIN...]      chains: one two three four five (default all, in parallel)
#   one    build.sh cli CLI_NAMES=r10m1 and its text and sha256 against bench/bin/p4j-r10m1; codecheck.sh (fncmp of
#          every function p4j-r10 -> p4j-r10m1 and p4j-r9 -> p4j-r10m1, sections, no thread-local storage); build.sh
#          equiv (the pinned totals), suite, ttest, heap, damage (ASan+UBSan); model/test.sh; lane SC's sc_test.sh (CRC
#          identity: native, scalar, ASan+UBSan, TSan); verify-r10f's sctest10 copied to probes-r10m1/vf/ (b4_pack_crc /
#          b4_unpack_crc against b4_pack / b4_unpack_ex and a bitwise oracle; native, scalar, x86, x86 SSE4.2, selfcheck,
#          ASan+UBSan, TSan; 8 OS threads at once; damaged frames); panel_builds -scalar -x86 -x86-scalar; old frames
#          (p4j-r4g, p4j-sf) decoded by p4j-r10m1 at 1-16 threads
#   two    verify-r7f's fdiff7.py NEW p4j-r10m1 BASE p4j-r10 (whole .kwb files): diffgen 0-399, vgen, oos, own6, own7, host
#   three  the same on R6FIX's tune and held sets
#   four   panel_cmp p4j-r10 -> p4j-r10m1, policies 7-12, threads 1 2 3 4 8 16 (whole .kwb files identical, both
#          decoders exact); TSan at 3-16 threads (probes-sc/tsan_sc.sh; probes-r9/tsan_r9.sh: 4, 8, 16); lane SC's
#          sc_damage.py (container damage, verdicts against p4j-r10); verify-r10-review's tests copied to
#          probes-r10m1/vr/ with BASE_TREE = p4j-r10: thr (TSan and ASan+UBSan, concurrent application threads,
#          wrappers and plain calls mixed), ffz and ffzts (frame damage, ASan+UBSan, line for line against p4j-r10: the
#          base side once with b4_pack()/b4_unpack_ex() and once, FFZ_BASE_R10=1, with p4j-r10's own wrappers), kwfz
#          (KWB1 damage, ASan+UBSan, three shell variants), crcbr
#   five   fdiff7.py on R6FIX's oos and ho sets and xgen; lane SC's sc_big.sh at threads 1 2 4 8 16 (128 MiB edges,
#          130 MiB, stored, empty, 1 byte); probes-r10m1/genkwb.py (SC's size classes as files, threads 1 2 4 8 16)
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
O=$V/native-perf-20261217
B=$O/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
W=$(cd "$H/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/m1/proofs
# CLAUDE 2026-12-28 (lane M1): was scratchpad/sv/bwt (probes-r10's path). That folder was emptied on 2026-12-28 near
# 00:00 (one .idx left), so the first run's model step found no blocks (rc=3, logs/proofs/model.log). scratchpad/bwt
# holds the same 33 block files (sha256 equal to r6fix/bwt, file for file); the step was rerun as chain `model`.
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/bwt
VF=/private/tmp/claude-501/s/022577916842/scratchpad/r8/vf/research/native59/phase4j/verify-r7f/fdiff7.py
L=$H/probes-r10m1/logs/proofs
FILES=$V/levels-speed-20261216/files.tsv
NEW=$B/p4j-r10m1
BASE=$B/p4j-r10
BASEC=3bd81304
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
basetree() { [ -d "$S/basetree/research/native59/phase4j" ] || { mkdir -p "$S/basetree" && git -C "$W" archive $BASEC research/native59/phase4j src | tar -x -C "$S/basetree"; }; }
chain_one() {
  step "$L/cli.log" env CLI_NAMES=r10m1 nice -n 10 bash "$H/build.sh" cli
  step "$L/cli-text.log" sh -c "TMPDIR='$S' sh '$H/probes-r6/textcmp.sh' '$W/build/p4j/p4j-r10m1' '$NEW'; shasum -a 256 '$W/build/p4j/p4j-r10m1' '$NEW'"
  step "$L/codecheck.log" sh "$H/probes-r10m1/codecheck.sh"
  for t in equiv suite ttest heap damage; do step "$L/$t.log" nice -n 10 bash "$H/build.sh" $t; done
  step "$L/model.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'; r=\$?; for f in '$S'/model/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
  step "$L/sc-test.log" sh "$H/probes-sc/sc_test.sh" "$S/sctest"
  step "$L/sc10.log" bash "$H/probes-r10m1/vf/sc10.sh" all "$L/sc10-run.log"
  step "$L/panel_builds.log" sh "$H/panel_builds.sh" "$W/build/p4j/p4j-r10m1" "$S/pb" "$FILES" -- "$W/build/p4j/p4j-r10m1-scalar" "$W/build/p4j/p4j-r10m1-x86" "$W/build/p4j/p4j-r10m1-x86-scalar"
  step "$L/olddec.log" sh "$H/probes-r9/olddec.sh" "$NEW" "$S/olddec" "$FILES" "$B/p4j-r4g" "$B/p4j-sf"
}
chain_model() { # the model step again, after the first run (see BWT above)
  step "$L/model-rerun.log" sh -c "cd '$H/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model2'; r=\$?; for f in '$S'/model2/*.log; do echo \"\$(basename \$f .log): \$(tail -n 1 \$f)\"; done; exit \$r"
}
chain_two() {
  step "$L/fd-sets.log" env NEW=$NEW BASE=$BASE TMP=$S/fd ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-sets.tsv" diffgen:0-399 vgen oos own6 own7 host
}
chain_three() {
  step "$L/fd-r6fix-a.log" env NEW=$NEW BASE=$BASE TMP=$S/fd6a ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-r6fix-a.tsv" r6fix:tune r6fix:held
}
chain_four() {
  basetree
  step "$L/panel_cmp.log" env POLICIES="7 8 9 10 11 12" THREADS="1 2 3 4 8 16" sh "$H/panel_cmp.sh" "$BASE" "$NEW" "$S/pc" "$FILES"
  step "$L/tsan-sc.log" env TMP_T=$S/tsan-sc sh "$H/probes-sc/tsan_sc.sh" "$L/tsan-sc.out"
  step "$L/tsan-r9.log" env TMP_T=$S/tsan-r9 sh "$H/probes-r9/tsan_r9.sh" "$L/tsan-r9.out"
  step "$L/sc-damage.log" python3 -I "$H/probes-sc/sc_damage.py" "$BASE" "$NEW" "$S/dmg" \
      $(awk -F'\t' '{print $4}' "$FILES")
  step "$L/vr-thr.log" sh "$H/probes-r10m1/vr/verify.sh" "$S/basetree" "$S/vr-thr" thr
  step "$L/vr-ffz.log" sh "$H/probes-r10m1/vr/verify.sh" "$S/basetree" "$S/vr-ffz" ffz ffzts
  step "$L/vr-ffz-r10wrap.log" env FFZ_BASE_R10=1 sh "$H/probes-r10m1/vr/verify.sh" "$S/basetree" "$S/vr-ffzw" ffz ffzts
  step "$L/vr-kwfz.log" sh "$H/probes-r10m1/vr/verify.sh" "$S/basetree" "$S/vr-kwfz" kwfz
  step "$L/vr-crcbr.log" sh "$H/probes-r10m1/vr/verify.sh" "$S/basetree" "$S/vr-crcbr" crcbr
}
chain_five() {
  step "$L/fd-r6fix-b.log" env NEW=$NEW BASE=$BASE TMP=$S/fd6b ENC="1 4" DEC="1 4" JOBS=1 \
      python3 -I "$VF" "$L/fd-r6fix-b.tsv" r6fix:oos r6fix:ho xgen
  step "$L/sc-big.log" env THREADS="1 2 4 8 16" sh "$H/probes-sc/sc_big.sh" "$BASE" "$NEW" "$S/big"
  step "$L/genkwb.log" python3 -I "$H/probes-r10m1/genkwb.py" "$BASE" "$NEW" "$S/genkwb" "$L/genkwb.tsv"
}
# the proof-suite lock
while ! mkdir "$LOCK" 2>/dev/null; do
  age=$(( $(date +%s) - $(stat -f %m "$LOCK") ))
  if [ $age -gt 5400 ]; then echo "stale proof-suite.lock removed by lane M1 $(date -u +%FT%TZ): $(cat "$LOCK/owner" 2>/dev/null)" >> "$L/summary.txt"; rm -rf "$LOCK"; continue; fi
  sleep 120
done
echo "M1 $(date -u +%FT%TZ) proofs_m1.sh (5 jobs)" > "$LOCK/owner"
( while [ -d "$LOCK" ]; do sleep 600; [ -d "$LOCK" ] && grep -q "^M1 " "$LOCK/owner" 2>/dev/null && touch "$LOCK"; done ) &
toucher=$!
trap 'kill $toucher 2>/dev/null; grep -q "^M1 " "$LOCK/owner" 2>/dev/null && rm -rf "$LOCK"' EXIT
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
chains=${*:-one two three four five}
pids=
for c in $chains; do ( chain_$c; echo "CHAIN $c DONE $(date -u +%FT%TZ)" >> "$L/summary.txt" ) & pids="$pids $!"; done
wait $pids
echo "PROOFS DONE $(date -u +%FT%TZ) ($chains)" >> "$L/summary.txt"
