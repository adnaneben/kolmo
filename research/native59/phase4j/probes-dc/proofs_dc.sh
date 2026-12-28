#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane DC): new file, test only (lane DR's probes-dr/proofs_dr.sh with BASE = p4j-r7c, NEW = p4j-dc,
# plus round 8's additions). The base proofs of plan/ROUND8.md section 3.0 and lane DC's own at the lane's final
# commit. Each step logs to $L/<step>.log and appends "rc=N". Waits for the quiet-window log to end in " end " before
# each step. Steps can be named as arguments (default: all). Trees in $S/trees: base = ef762266 (git archive, made
# beforehand: base-full.tar), my = this commit + verify-r7-review of claude/p4j-r7-review (r7review.tar).
#   sh proofs_dc.sh [STEP...]
W=$(cd "$(dirname "$0")/../../../.." && pwd -P)
P=$W/research/native59/phase4j
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
O=$V/native-perf-20261217
L=$P/probes-dc/logs
S=/private/tmp/claude-501/s/022577916842/scratchpad/dc/proofs
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/bwt
T=$S/trees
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
    for t in guard sa sabig ring; do OUT=$S/r7review sh "$R/verify-r7-review/verify.sh" "$B" $t > "$L/review-$t.log" 2>&1; r=$?
        echo "$t rc=$r"; [ $r = 0 ] || rc=1; done
    for v in ts lanes compact default big; do OUT=$S/r7review sh "$R/verify-r7-review/fuzz.sh" "$B" $v > "$L/review-fuzz-$v.log" 2>&1; r=$?
        echo "fuzz $v rc=$r $(tail -n 1 "$L/review-fuzz-$v.log")"; [ $r = 0 ] || rc=1; done
    return $rc
}
# shellcheck disable=SC2086
want panel_cmp && step panel_cmp env POLICIES="7 8 9 10 11 12" THREADS="1 4" sh "$P/panel_cmp.sh" "$BIN/p4j-r7c" "$BIN/p4j-dc" "$S/pc" $PANELS
want fncmp && step fncmp sh -c "nm '$BIN/p4j-r7c' | awk '\$2 ~ /[tT]/ {sub(/^_/,\"\",\$3); print \$3}' | sort | xargs sh '$P/probes-d2/fncmp.sh' '$BIN/p4j-r7c' '$BIN/p4j-dc'"
want dcdiff && step dcdiff env JOBS=2 python3 -I "$P/probes-dc/dcdiff.py" "$L/dcdiff.tsv" diffgen:0-400 vgen
want dcdiff_sets && step dcdiff_sets env JOBS=2 SETPOL="8 10" python3 -I "$P/probes-dc/dcdiff.py" "$L/dcdiff_sets.tsv" r6fix:oos r6fix:ho r6fix:held r6fix:tune xgen
want equiv && step equiv nice -n 10 sh "$P/build.sh" equiv
want suite && step suite nice -n 10 sh "$P/build.sh" suite
want ttest && step ttest nice -n 10 sh "$P/build.sh" ttest
want heap && step heap nice -n 10 sh "$P/build.sh" heap
want damage && step damage env DAMAGE_FILES="$V/impact/corpus/dev-small/xml__silesia-xml-1m $V/impact/corpus/dev/audio__esc50-1-100032 $V/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf" nice -n 10 sh "$P/build.sh" damage
want model && step model sh -c "cd '$P/model' && nice -n 10 sh build.sh && sh test.sh '$BWT' '$S/model'"
want model && for f in "$S"/model/*.log; do echo "$(basename "$f" .log): $(tail -n 1 "$f")"; done >> "$L/model.log"
want pjlinks && step pjlinks sh -c "nice -n 10 sh '$P/probes-d1/build.sh' pjtest '$S/pjt' && sh '$P/probes-d1/pjtest_links.sh' '$S/pjt' '$BWT' '$S/pjlinks'"
want pjlinks && for f in "$S"/pjlinks/*.log; do echo "$(basename "$f" .log): $(tail -n 1 "$f")"; done >> "$L/pjlinks.log"
# the link differential (lane D1): every panel file and policy 7-12 decoded by a command line whose frame decoder
# checks every block it decodes through the links against pjm_dec_t() + the column build; at 1 and 4 threads
want lcpanel && step lcpanel sh -c "nice -n 10 sh '$P/probes-d1/build.sh' linkcli '$S/linkcli' && sh '$P/probes-d1/lcpanel.sh' '$S/linkcli' && THREADS=4 sh '$P/probes-d1/lcpanel.sh' '$S/linkcli'"
want linkdiff && step linkdiff sh -c "nice -n 10 sh '$P/probes-d1/build.sh' linkdiff '$S/linkdiff' && nice -n 10 '$S/linkdiff'"
want walkdiff && step walkdiff sh -c "sh '$P/probes-dw/build.sh' walkdiff-o2 -O2 && nice -n 10 '$W/build/p4j-dw/walkdiff-o2'"
want deep && step deep sh "$P/probes-dc/deep.sh" "$T/base/research/native59/phase4j/model/pjm.c" "$S/deep"
# shellcheck disable=SC2086
want panel_builds && step panel_builds sh "$P/panel_builds.sh" "$W/build/p4j/p4j-dc" "$S/pb" $PANELS -- "$W/build/p4j/p4j-dc-scalar" "$W/build/p4j/p4j-dc-x86" "$W/build/p4j/p4j-dc-x86-scalar"
want review && step review review
echo "PROOFS DONE $(date -u +%FT%TZ)" >> "$L/proofs-head.txt"
