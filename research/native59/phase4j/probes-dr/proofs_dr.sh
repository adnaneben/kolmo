#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane DR): new file, test only (lane DA's probes-da/proofs_da.sh with NEW = p4j-dr, plus D1's
# pjtest_links.sh, the round-6 review tests and the object-code comparison). The base proofs of plan/ROUND7.md
# section 3 at lane DR's final commit. Each step logs to $L/<step>.log and appends "rc=N". Waits for the quiet-window
# log to end in " end " before each step. Steps can be named as arguments (default: all).
#   sh proofs_dr.sh [STEP...]
W=$(cd "$(dirname "$0")/../../../.." && pwd -P)
P=$W/research/native59/phase4j
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
O=$V/native-perf-20261217
L=$P/probes-dr/logs
S=/private/tmp/claude-501/s/022577916842/scratchpad/dr
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/sv/bwt
T=$S/trees        # git archive of this commit (+ verify-r6-review of claude/p4j-r6-review) and of b56dd3a4 (base)
BIN=$O/bench/bin
mkdir -p "$S/pc" "$S/pb" "$L"
quiet() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 180; done; }
step() { name=$1; shift; quiet; echo "start $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" > "$L/$name.log"
         "$@" >> "$L/$name.log" 2>&1; echo "rc=$?" >> "$L/$name.log"; echo "end $(date -u +%FT%TZ)" >> "$L/$name.log"; }
want() { [ -z "$STEPS" ] || echo " $STEPS " | grep -q " $1 "; }
STEPS="$*"
git -C "$W" rev-parse HEAD > "$L/proofs-head.txt"; git -C "$W" status --short >> "$L/proofs-head.txt"
PANELS="$O/bench/panel-quick.tsv $O/bench/panel-rest.tsv"
review() {
    R=$T/my/research/native59/phase4j; B=$T/base/research/native59/phase4j; rc=0
    for t in links sa ring guard; do sh "$R/verify-r6-review/verify.sh" "$B" $t > "$L/review-$t.log" 2>&1; r=$?
        echo "$t rc=$r"; [ $r = 0 ] || rc=1; done
    for v in default compact ts; do sh "$R/verify-r6-review/fuzz.sh" "$B" $v > "$L/review-fuzz-$v.log" 2>&1; r=$?
        echo "fuzz $v rc=$r $(tail -n 1 "$L/review-fuzz-$v.log")"; [ $r = 0 ] || rc=1; done
    return $rc
}
# shellcheck disable=SC2086
want panel_cmp && step panel_cmp env POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$P/panel_cmp.sh" "$BIN/p4j-r6fix" "$BIN/p4j-dr" "$S/pc" $PANELS
# every function symbol of the command line (logs/fns.txt, from otool -tv of p4j-r6fix), padding dropped
want fncmp && step fncmp sh -c "xargs sh '$P/probes-dr/fncmp2.sh' '$BIN/p4j-r6fix' '$BIN/p4j-dr' < '$L/fns.txt'"
want drdiff && step drdiff env JOBS=2 python3 -I "$P/probes-dr/drdiff.py" "$L/drdiff.tsv" diffgen:0-400 vgen
want drdiff_lite && step drdiff_lite env JOBS=2 python3 -I "$P/probes-dr/drdiff.py" "$L/drdiff_lite.tsv" r6fix:oos r6fix:ho r6fix:held r6fix:tune xgen
want equiv && step equiv nice -n 10 sh "$P/build.sh" equiv
want suite && step suite nice -n 10 sh "$P/build.sh" suite
want ttest && step ttest nice -n 10 sh "$P/build.sh" ttest
want heap && step heap nice -n 10 sh "$P/build.sh" heap
want damage && step damage env DAMAGE_FILES="$V/impact/corpus/dev-small/xml__silesia-xml-1m $V/impact/corpus/dev/audio__esc50-1-100032 $V/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf" nice -n 10 sh "$P/build.sh" damage
want model && step model sh -c "cd '$P/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'"
want model && for f in "$S"/model/*.log; do echo "$(basename "$f" .log): $(tail -n 1 "$f")"; done >> "$L/model.log"
want pjlinks && step pjlinks sh -c "nice -n 10 sh '$P/probes-d1/build.sh' pjtest '$S/pjt' && sh '$P/probes-d1/pjtest_links.sh' '$S/pjt' '$BWT' '$S/pjlinks'"
want pjlinks && for f in "$S"/pjlinks/*.log; do echo "$(basename "$f" .log): $(tail -n 1 "$f")"; done >> "$L/pjlinks.log"
# shellcheck disable=SC2086
want panel_builds && step panel_builds sh "$P/panel_builds.sh" "$W/build/p4j/p4j-dr" "$S/pb" $PANELS -- "$W/build/p4j/p4j-dr-scalar" "$W/build/p4j/p4j-dr-x86" "$W/build/p4j/p4j-dr-x86-scalar"
want review && step review review
echo "PROOFS DONE $(date -u +%FT%TZ)" >> "$L/proofs-head.txt"
