#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): new file, not Codex code. ROUND6.md lane M1's sorter proofs on this tree: lane V's vab
# (probes-v/build.sh, V_BASE=claude/p4j-rf) `vab check` on the 30 panel files at 1, 2, 4 and 8 threads (suffix array,
# column and rows equal to p4j-rf's sorter, slices and generated hard kinds included), and vab_tsan (lane K's tiny
# windows, ThreadSanitizer) at 2, 4 and 8 threads on six panel files at a 4 MiB cap, as lane V ran them.
#   sh probes-m1/sortcheck.sh LOG PANELLIST
set -u
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
LOG=$1; LIST=$2; : > "$LOG"
cd "$here"
V_BASE=claude/p4j-rf sh probes-v/build.sh vab vab_tsan >> "$LOG" 2>&1 || { echo "build FAIL" >> "$LOG"; exit 1; }
for t in 1 2 4 8; do
    echo "T=$t" >> "$LOG"
    nice -n 10 "$root/build/p4j/vab" check $t $(cat "$LIST") 2>&1 | grep -v '^file ' >> "$LOG"
done
six=${SIX:-$(head -n 6 "$LIST")}
for t in 2 4 8; do
    echo "tsan T=$t" >> "$LOG"
    SB_CAP=4194304 TSAN_OPTIONS="halt_on_error=1 exitcode=66" nice -n 10 "$root/build/p4j/vab_tsan" check $t $six 2>&1 | grep -v '^file ' >> "$LOG"
done
grep -c "WARNING: ThreadSanitizer" "$LOG" | sed 's/^/ThreadSanitizer warnings: /' >> "$LOG"
echo "SORTCHECK DONE" >> "$LOG"
