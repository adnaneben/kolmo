#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code (probes-r8/fnsteps.sh for round 9). Machine code of the
# round-9 stages: probes-r6/textcmp.sh (whole __text) and probes-r7/fncmp_np.py (per function, trailing alignment
# padding dropped). Only HW changes codec code this round (BW, IK, IP, DQ: no codec file changed), so:
#   p4j-r8 -> p4j-r9     must differ in exactly HW's three functions (dec_fast, dec_fast_lp, dec_fast_lc);
#   p4j-hw -> p4j-r9     must be identical (the integrated codec tree equals claude/p4j-hw's);
#   p4j-r8 -> p4j-r9-b0  the base rebuilt today: identical (control for "freshly linked" image pages);
#   p4j-r8 -> p4j-bw/dq  the no-code lanes' own binaries: identical.
#   sh probes-r9/fnsteps.sh > probes-r9/logs/fnsteps.log
here=$(cd "$(dirname "$0")" && pwd)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
L=$here/logs
for pr in "p4j-r8 p4j-r9-b0" "p4j-hw p4j-r9" "p4j-r8 p4j-bw" "p4j-r8 p4j-dq" "p4j-r8 p4j-r9"; do
    set -- $pr
    echo "== text $1 vs $2: $(sh "$here/../probes-r6/textcmp.sh" "$B/$1" "$B/$2")"
done
for pr in "p4j-r8 p4j-r9" "p4j-hw p4j-r9" "p4j-r8 p4j-r9-b0" "p4j-r8 p4j-bw" "p4j-r8 p4j-hw"; do
    set -- $pr
    python3 -I "$here/../probes-r7/fncmp_np.py" "$B/$1" "$B/$2" > "$L/fncmp-$1-$2.txt"
    echo "== $1 -> $2: $(grep -c '^same' "$L/fncmp-$1-$2.txt") same, $(grep -vc '^same\|^FNCMP' "$L/fncmp-$1-$2.txt") differ:"
    grep -v '^same\|^FNCMP' "$L/fncmp-$1-$2.txt" | awk '{printf "%s ", $2} END {print ""}'
done
for f in p4j-r9 p4j-r9-aa p4j-r9-b0; do (cd "$B" && shasum -a 256 "$f"); done
