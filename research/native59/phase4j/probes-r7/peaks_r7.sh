#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): copy of probes-d1/peaks.sh that calls probes-r7/peaks_d1_r7.py (scratch folder r7/).
# CLAUDE 2026-12-24 (lane D1): decoder peaks per file (plan/ROUND6.md lane D1, proof 6): for every file of LIST (default
# the 30-file panel), every policy 7-12 and threads 1 and 4, peaks_d1_r7.py d (max of 3 alternated decodes of ru_maxrss and
# peak footprint) for REF and NEW; one line each. A last line counts the cases where NEW is above REF.
#   sh peaks.sh REF NEW [LIST.tsv]
here=$(cd "$(dirname "$0")" && pwd)
REF=$1; NEW=$2; LIST=${3:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/levels-speed-20261216/files.tsv}
above=0; cases=0
while IFS="$(printf '\t')" read fam kind bytes path; do
  for t in 1 4; do
    for p in 7 8 9 10 11 12; do
      line=$(nice -n 10 python3 -I "$here/peaks_d1_r7.py" d $p $t "$path" "$REF" "$NEW") || { echo "FAIL $path $p $t"; above=$((above+1)); continue; }
      echo "$line"
      # fields: ... REFNAME rss A fp B  NEWNAME rss C fp D
      if echo "$line" | awk '{exit !($(NF-2) > $(NF-7) || $NF > $(NF-5))}'; then above=$((above+1)); echo "ABOVE $line"; fi
      cases=$((cases+1))
    done
  done
done < "$LIST"
echo "PEAKS DONE cases $cases above $above"
