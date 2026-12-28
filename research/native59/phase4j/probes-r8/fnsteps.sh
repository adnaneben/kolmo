#!/bin/sh
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code (probes-r7/fnsteps.sh for round 8). probes-r7/fncmp_np.py over
# the merge steps: which functions' machine code each merge changed (logs/fncmp-A-B.txt), and each lane's own binary
# against the integrated stage; plus probes-r6/textcmp.sh of the rebuilt base against p4j-r7c and of every lane binary
# against the stage that adds it. Trailing alignment padding is dropped (lane DR's 64-byte aligned decoders).
here=$(cd "$(dirname "$0")" && pwd)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
echo "== text: $(sh "$here/../probes-r6/textcmp.sh" "$B/p4j-r7c" "$B/p4j-r8-b0")"
echo "== text: $(sh "$here/../probes-r6/textcmp.sh" "$B/p4j-il" "$B/p4j-r8-s1")"
for pr in "p4j-r7c p4j-r8-s1" "p4j-r8-s1 p4j-r8-s2" "p4j-r8-s2 p4j-r8-s3" "p4j-r8-s3 p4j-r8" "p4j-r7c p4j-r8" \
          "p4j-il p4j-r8-s1" "p4j-bf p4j-r8-s2" "p4j-el p4j-r8-s3" "p4j-dc p4j-r8" \
          "p4j-r7c p4j-il" "p4j-r7c p4j-bf" "p4j-r7c p4j-el" "p4j-r7c p4j-dc"; do
    set -- $pr
    python3 -I "$here/../probes-r7/fncmp_np.py" "$B/$1" "$B/$2" > "$here/logs/fncmp-$1-$2.txt"
    echo "== $1 -> $2: $(grep -c '^same' "$here/logs/fncmp-$1-$2.txt") same, $(grep -vc '^same\|^FNCMP' "$here/logs/fncmp-$1-$2.txt") differ:"
    grep -v '^same\|^FNCMP' "$here/logs/fncmp-$1-$2.txt" | awk '{printf "%s ", $2} END {print ""}'
done
