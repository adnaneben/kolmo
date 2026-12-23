#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-23 (lane SF): new file, test only: the review's cyc.sh with a third binary. Decode cycles of
# p4j-r4g, p4j-s and a candidate (CAND), one thread, alternating, minimum of REPS; /usr/bin/time -l "cycles
# elapsed"; the frames of p4j-r4g and the candidate must be identical and every output exact.
#   cyc3.sh POLICY FILE [REPS]
set -eu
BIN=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
QW=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
CAND=${CAND:-$BIN/p4j-sf}
T=${T:-/private/tmp/claude-501/s/022577916842/scratchpad/sf/cyc}
mkdir -p "$T"
until tail -1 "$QW" | grep -q " end "; do sleep 180; done
p=$1; f=$2; reps=${3:-7}
KW_POLICY=$p KW_THREADS=1 "$BIN/p4j-r4g" c "$f" "$T/r.kw"
KW_POLICY=$p KW_THREADS=1 "$CAND" c "$f" "$T/c.kw"
cmp -s "$T/c.kw" "$T/r.kw" || { echo "FRAMES DIFFER $f"; exit 1; }
br=0; bs=0; bc=0; i=0
while [ $i -lt "$reps" ]; do
  for v in r s c; do
    case $v in r) b=$BIN/p4j-r4g;; s) b=$BIN/p4j-s;; c) b=$CAND;; esac
    c=$( { KW_THREADS=1 /usr/bin/time -l "$b" d "$T/r.kw" "$T/out.$v" >/dev/null; } 2>&1 | awk '/cycles elapsed/ {print $1}')
    cmp -s "$T/out.$v" "$f" || { echo "WRONG OUTPUT $v $f"; exit 1; }
    case $v in
      r) if [ $br = 0 ] || [ $c -lt $br ]; then br=$c; fi ;;
      s) if [ $bs = 0 ] || [ $c -lt $bs ]; then bs=$c; fi ;;
      c) if [ $bc = 0 ] || [ $c -lt $bc ]; then bc=$c; fi ;;
    esac
  done
  i=$((i+1))
done
n=$(wc -c < "$f" | tr -d ' ')
python3 -I -c "import sys;r,s,c,n=map(int,sys.argv[1:5]);print('%s p=%s n=%d r4g %.2f s %.2f (%+.2f%%) cand %.2f c/B (%+.2f%% vs r4g)'%(sys.argv[5],sys.argv[6],n,r/n,s/n,100*(s-r)/r,c/n,100*(c-r)/r))" $br $bs $bc $n "$(basename $f)" $p
