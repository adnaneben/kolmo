#!/bin/sh
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code (probes-r6/fnsteps.sh for round 7). probes-r6/fncmp.py over the
# merge steps: which functions' machine code each merge changed (logs/fncmp-A-B.txt), and each lane's own binary
# against the integrated stage. Trailing alignment padding (lane DR's 64-byte aligned decoders) is dropped before the
# comparison (FNCMP_NOPAD=1 path below: udf/nop words at a function's end).
here=$(cd "$(dirname "$0")" && pwd)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
for pr in "p4j-r6fix p4j-r7-s1" "p4j-r7-s1 p4j-r7-s2" "p4j-r7-s2 p4j-r7-s3" "p4j-r7-s3 p4j-r7" "p4j-r6fix p4j-r7" \
          "p4j-gt p4j-r7-s1" "p4j-dw p4j-r7-s2" "p4j-dr p4j-r7-s3" "p4j-en p4j-r7" "p4j-da p4j-r6fix" \
          "p4j-dw p4j-r7-dwdr" "p4j-dr p4j-r7-dwdr"; do
    set -- $pr
    python3 -I "$here/fncmp_np.py" "$B/$1" "$B/$2" > "$here/logs/fncmp-$1-$2.txt"
    echo "== $1 -> $2: $(grep -c '^same' "$here/logs/fncmp-$1-$2.txt") same, $(grep -vc '^same\|^FNCMP' "$here/logs/fncmp-$1-$2.txt") differ:"
    grep -v '^same\|^FNCMP' "$here/logs/fncmp-$1-$2.txt" | awk '{printf "%s ", $2} END {print ""}'
done
