#!/bin/sh
# CLAUDE 2026-12-18 (lane R4F): test only. The CRC thread after task 2 (frame.c pack_j(): started only when
# min(threads, count) * j_inner(threads, count) < threads). Inputs with one block (webster, 41 MB) and with two
# blocks (probes-p/mk64.py four-34 MiB: two 17 MiB blocks by lane P's P7 rule); policies 7 and 9; encode at 1, 2, 3, 4, 5,
# 8 threads (3 and 5 with two blocks are the cases that start the CRC thread); every frame must equal the one-thread
# frame and p4j-r4's, and decode exactly at the same thread count.
#   crcthreads.sh NEWBIN
NEW=$1
V=$(cd "$(dirname "$0")" && pwd -P)
R4=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/p4j-r4
T=/private/tmp/claude-501/s/022577916842/scratchpad/r4f/crc
mkdir -p $T
python3 -I $V/../probes-p/mk64.py four-35651584 $T/four34
cp /Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/webster $T/webster
bad=0; n=0
for f in four34 webster; do
    for p in 7 9; do
        KW_POLICY=$p KW_THREADS=1 $R4 c $T/$f $T/ref
        for t in 1 2 3 4 5 8; do
            KW_POLICY=$p KW_THREADS=$t $NEW c $T/$f $T/new
            KW_THREADS=$t $NEW d $T/new $T/out
            if cmp -s $T/ref $T/new && cmp -s $T/out $T/$f; then r=same; else r=BAD; bad=$((bad+1)); fi
            n=$((n+1))
            echo "$r $f policy=$p threads=$t $(wc -c < $T/new | tr -d ' ') $(python3 -I $V/kwparse.py $T/new)"
        done
    done
done
echo "crcthreads: $n cases, $bad bad"
rm -rf $T
