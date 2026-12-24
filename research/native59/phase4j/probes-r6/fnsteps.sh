#!/bin/sh
# CLAUDE 2026-12-24 (lane R6): new file, not Codex code. fncmp.py over the merge steps: which functions' machine code
# each merge changed (logs/fncmp-A-B.txt) and, for each lane, the integrated stage against the lane's own binary.
here=$(cd "$(dirname "$0")" && pwd)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
for pr in "p4j-rf p4j-r6p0" "p4j-r6p0 p4j-r6-s1" "p4j-r6-s1 p4j-r6-s2" "p4j-r6-s2 p4j-r6-s4" "p4j-r6-s4 p4j-r6" \
          "p4j-m1 p4j-r6-s1" "p4j-e1 p4j-r6-s2" "p4j-d2 p4j-r6p0" "p4j-d1 p4j-r6-s4" "p4j-g2 p4j-r6"; do
    set -- $pr
    python3 -I "$here/fncmp.py" "$B/$1" "$B/$2" > "$here/logs/fncmp-$1-$2.txt"
    echo "== $1 -> $2: $(tail -n 1 "$here/logs/fncmp-$1-$2.txt")"
    grep -v '^same\|^FNCMP' "$here/logs/fncmp-$1-$2.txt" | awk '{printf "%s ", $2} END {print ""}'
done
