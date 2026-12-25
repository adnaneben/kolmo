#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): copy of probes-dw/threads.sh with the scratch folder r7/ (test only).
# CLAUDE 2026-12-25 (lane DW): lane D1's probes-d1/threads.sh with the base p4j-r6fix for p4j-r6fix. Exact decodes at several thread counts (plan/ROUND6.md lane D1, proof 3). For every
# file of LIST (default the 30-file panel) and every policy 7-12, frames written at one thread by the base p4j-r6fix
# and by the older p4j-r4g and p4j-sf (bench/bin), each decoded by NEW at 1, 2, 3, 4, 8 and 16 threads and compared
# with the input. One line per file and policy: the number of exact decodes of the 18 and any failure.
#   sh threads.sh NEW [LIST.tsv]
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
NEW=$1; LIST=${2:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/levels-speed-20261216/files.tsv}
S=/private/tmp/claude-501/s/022577916842/scratchpad/r7/thr$$
mkdir -p $S
fails=0
while IFS="$(printf '\t')" read fam kind bytes path; do
  for p in 7 8 9 10 11 12; do
    ok=0; bad=""
    for enc in p4j-r6fix p4j-r4g p4j-sf; do
      KW_THREADS=1 KW_POLICY=$p nice -n 10 $B/$enc c "$path" $S/x.p >/dev/null 2>&1 || { bad="$bad enc:$enc"; continue; }
      for t in 1 2 3 4 8 16; do
        if KW_THREADS=$t nice -n 10 $NEW d $S/x.p $S/x.d >/dev/null 2>&1 && cmp -s "$path" $S/x.d; then ok=$((ok+1))
        else bad="$bad $enc:T$t"; fails=$((fails+1)); fi
      done
    done
    echo "$(basename "$path") $p exact $ok/18$bad"
  done
done < $LIST
rm -rf $S
echo "THREADS DONE failures $fails"
