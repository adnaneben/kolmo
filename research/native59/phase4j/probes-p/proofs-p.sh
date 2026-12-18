#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane P): new file, not Codex code. Lane P's proof run (lanes/P.md, "Checks"); not built.
#   proofs-p.sh OUTDIR [STEP...]     steps: cmp threads builds sizes tsan rep  (default: all, in that order)
# cmp      frames of bench/bin/p4j-r3 and build/p4j/p4j-p byte-identical, policies 7-12 at 1 and 4 threads, both
#          decode exactly (panel_cmp.sh; stops at the first difference)
# threads  p4j-p frames identical at 1, 2, 4 and 8 threads for policies 7-12, each decoded at each count
# builds   p4j-p against p4j-p-scalar, p4j-p-x86, p4j-p-x86-scalar (Rosetta), policies 7-12 (panel_builds.sh)
# sizes    32, 64 and 128 MiB inputs, -1/0/+1 byte (verifier's gen3.py big-N), and lane P's two 64 MiB inputs:
#          p4j-p frame at 1 and 4 threads identical, decoded exactly at 1 and 4, and compared with p4j-r3's frame
# tsan     p4j-p built with -fsanitize=thread: encode/decode at 4 and 8 threads (prefilter thread P5, CRC thread P6,
#          two-block split P7, lane K's sort team, PJM segments); any ThreadSanitizer warning is a finding
# rep      200 encodes at 4 threads of three files (policy 9), every frame equal to the one-thread frame
set -u
O=$1; shift; mkdir -p "$O"
STEPS=${*:-cmp threads builds sizes tsan rep}
H=$(cd "$(dirname "$0")/.." && pwd -P)
ROOT=$(cd "$H/../../.." && pwd -P)
D=$ROOT/build/p4j
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
T=/private/tmp/claude-501/s/022577916842/scratchpad/laneP/proofs; mkdir -p $T
PANELS="$B/panel-quick.tsv $B/panel-rest.tsv"
GEN3=${GEN3:-/private/tmp/claude-501/s/022577916842/scratchpad/laneP/v3/gen3.py}
PB=$D/p4j-p
for s in $STEPS; do case $s in
cmp)
    POLICIES="7 8 9 10 11 12" THREADS="1 4" sh $H/panel_cmp.sh $B/bin/p4j-r3 $PB $T/cmp $PANELS > $O/cmp.log 2>&1
    echo "cmp rc=$? $(tail -1 $O/cmp.log)" ;;
threads)
    : > $O/threads.log
    for p in 7 8 9 10 11 12; do
        KW_POLICY=$p THREADS="1 2 4 8" sh $H/panel_threads.sh $PB $T/thr $PANELS > $T/thr.log 2>&1; rc=$?
        echo "policy $p rc=$rc $(tail -1 $T/thr.log)" >> $O/threads.log; cat $T/thr.log >> $O/threads.log
    done
    echo "threads $(grep -c 'ALL SAME' $O/threads.log)/6 policies ALL SAME" ;;
builds)
    sh $H/panel_builds.sh $PB $T/bld $PANELS -- $D/p4j-p-scalar $D/p4j-p-x86 $D/p4j-p-x86-scalar > $O/builds.log 2>&1
    echo "builds rc=$? $(tail -1 $O/builds.log)" ;;
sizes)
    : > $O/sizes.log
    for name in big-33554431 big-33554432 big-33554433 big-67108863 big-67108864 big-67108865 big-134217727 big-134217728 big-134217729 wa-67108864 four16 four-35651584; do
        case $name in big-*) python3 -I $GEN3 $name $T/in ;; *) python3 -I $H/probes-p/mk64.py $name $T/in ;; esac
        for p in 9 12; do
            KW_POLICY=$p KW_THREADS=1 nice -n 10 $PB c $T/in $T/f1; KW_POLICY=$p KW_THREADS=4 nice -n 10 $PB c $T/in $T/f4
            KW_POLICY=$p KW_THREADS=1 nice -n 10 $B/bin/p4j-r3 c $T/in $T/fr
            same=same; cmp -s $T/f1 $T/f4 || same=DIFF
            r3=r3-same; cmp -s $T/f1 $T/fr || r3="r3-diff($(wc -c < $T/fr | tr -d ' '))"
            ok=exact
            for t in 1 4; do KW_THREADS=$t nice -n 10 $PB d $T/f4 $T/o; cmp -s $T/o $T/in || ok=WRONG; done
            echo "$name p=$p out=$(wc -c < $T/f1 | tr -d ' ') 1T/4T $same dec $ok $r3 $(python3 $H/probes-l/frames.py --parse $T/f1 | cut -d' ' -f2-5)" >> $O/sizes.log
        done
        rm -f $T/in $T/f1 $T/f4 $T/fr $T/o
    done
    echo "sizes $(grep -c 'same dec exact' $O/sizes.log) of $(wc -l < $O/sizes.log | tr -d ' ') ok" ;;
tsan)
    cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I$B/wrappers -I$H -I$ROOT/src $H/cli.c $H/frame.c $H/sort.c \
        $H/inverse.c $H/model/pjm.c $ROOT/src/algo/krans.c $ROOT/src/algo/par.c -lpthread -o $D/p4j-p-tsan
    python3 -I $GEN3 seg-8388609 $T/w8; head -c 6000000 $C/corpus/akiyo_cif.y4m > $T/ak6
    head -c 3000000 $C/formats/columnar/corpus/dev/owid_co2.uncompressed.feather > $T/fe3
    python3 -I $H/probes-p/mk64.py four-35651584 $T/four34
    : > $O/tsan.log
    for f in $T/w8 $T/ak6 $T/fe3 $T/four34; do
        for p in 7 9 12; do
            for t in 4 8; do
                KW_POLICY=$p KW_THREADS=$t $D/p4j-p-tsan c $f $T/kw 2> $T/err.c; rc=$?
                KW_THREADS=$t $D/p4j-p-tsan d $T/kw $T/out 2> $T/err.d; rd=$?
                cmp -s $T/out $f && r=exact || r=WRONG
                w=$(cat $T/err.c $T/err.d | grep -c 'WARNING: ThreadSanitizer')
                echo "tsan $(basename $f) p=$p t=$t enc rc=$rc dec rc=$rd $r warnings=$w" >> $O/tsan.log
                [ "$w" = 0 ] || cat $T/err.c $T/err.d | grep -A30 'WARNING: ThreadSanitizer' | head -60 >> $O/tsan.log
            done
        done
    done
    rm -f $T/w8 $T/ak6 $T/fe3 $T/four34 $T/kw $T/out $T/err.c $T/err.d
    echo "tsan $(grep -c 'warnings=0' $O/tsan.log) of $(grep -c '^tsan' $O/tsan.log) runs clean, $(grep -c exact $O/tsan.log) exact" ;;
rep)
    P=9 THREADS=4 sh /private/tmp/claude-501/s/022577916842/scratchpad/laneP/v3/rep200.sh $PB $T/rep 200 \
        $C/corpus/akiyo_cif.y4m $C/formats/columnar/corpus/dev/owid_co2.uncompressed.feather $C/corpus/ooffice > $O/rep.log 2>&1
    echo "rep $(tail -1 $O/rep.log)" ;;
esac; done
echo "PROOFS DONE"
