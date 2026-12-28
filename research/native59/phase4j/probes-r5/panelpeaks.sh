#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code; an integration helper kept as a record (scratch paths as used).
# panelpeaks.sh OUT: max-of-3 ru_maxrss / footprint per panel file (peaks.py), lite with p4j-sf, p4j-t, p4j-r5 at 1T
# and 4T; mix and fast with p4j-sf and p4j-r5 at 4T. Encode (c) and decode (d: each binary decodes its own frame).
S=/private/tmp/claude-501/s/022577916842/scratchpad
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
OUT=$1; : > "$OUT"
cat $B/panel-quick.tsv $B/panel-rest.tsv | while IFS='	' read -r fam kind bytes path; do
    [ -n "$path" ] || continue
    for t in 1 4; do
        python3 $S/peaks.py c 8 $t "$path" $B/bin/p4j-sf $B/bin/p4j-t $B/bin/p4j-r5 >> "$OUT"
        python3 $S/peaks.py d 8 $t "$path" $B/bin/p4j-r5 $B/bin/p4j-t $B/bin/p4j-sf >> "$OUT"
    done
    for p in 9 10; do
        python3 $S/peaks.py c $p 4 "$path" $B/bin/p4j-sf $B/bin/p4j-r5 >> "$OUT"
        python3 $S/peaks.py d $p 4 "$path" $B/bin/p4j-r5 $B/bin/p4j-sf >> "$OUT"
    done
done
echo DONE >> "$OUT"
