#!/bin/sh
# CLAUDE 2026-12-18 (lane R4F): proof (a) of lanes/R4F.md. The R4 verifier's P1 inputs (p1gen.py: webster pieces,
# a first quarter that repeats a little, quarters 2-4 copies of it) at 1, 4 and 16 MiB, EVERY = 6, 8, 10, 16, coded
# with policies 8, 9, 10 by p4j-r3 and by NEWBIN (one thread); frames compared byte for byte, NEWBIN's frame decoded.
# Also prints p4j-r4's size, to show which inputs P1 had changed. Test only.
#   p1check.sh NEWBIN
NEW=$1
V=$(cd "$(dirname "$0")" && pwd -P)
BIN=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
T=/private/tmp/claude-501/s/022577916842/scratchpad/r4f/p1
mkdir -p $T
same=0; diff=0
for n in 1048576 4194304 16777216; do
    for e in 6 8 10 16; do
        python3 -I $V/p1gen.py $n $e $T/in
        for p in 8 9 10; do
            KW_POLICY=$p $BIN/p4j-r3 c $T/in $T/a3; KW_POLICY=$p $BIN/p4j-r4 c $T/in $T/a4; KW_POLICY=$p $NEW c $T/in $T/af
            $NEW d $T/af $T/o && cmp -s $T/o $T/in && rt=ok || rt=FAIL
            if cmp -s $T/a3 $T/af; then r=SAME; same=$((same+1)); else r=DIFF; diff=$((diff+1)); fi
            echo "n=$n every=$e p=$p r3=$(wc -c < $T/a3 | tr -d ' ') r4=$(wc -c < $T/a4 | tr -d ' ') new=$(wc -c < $T/af | tr -d ' ') new-vs-r3=$r rt=$rt | new $(python3 -I $V/kwparse.py $T/af)"
        done
    done
done
echo "p1check: $same same as p4j-r3, $diff different"
rm -f $T/in $T/a3 $T/a4 $T/af $T/o
