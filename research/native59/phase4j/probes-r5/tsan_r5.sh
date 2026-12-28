#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane R5): new file, not Codex code. ThreadSanitizer on the INTEGRATED build (ROUND5.md section 5:
# TSan at 4 and 8 threads). Copy of lane T's probes-t/tsan.sh with three changes: every policy 7-12 (T: 8, 9, 10), a
# fourth input (webster, 41 MB: its compressed frame is above 1 MiB, so the decode takes lane U's input release, the
# two-pass schedule of b4_unpack_ex() through kwrap_p4j.h), and the binary is built from this tree's cli.c (so the
# decoder runs lane U's shell). Inputs 32 MiB + 1, 48 MiB, 64 MiB: probes-p/mk64.py wa-N (webster + akiyo cut to N
# bytes); policy 8 (lite) takes lane T's in-order path there, 7 and 9-12 the parallel one. Each case is coded and
# decoded at the same thread count; any TSan report or mismatch fails.
#   sh tsan_r5.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
WEB=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/webster
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/r5/tsan}
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c inverse.c \
   model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
bad=0
for n in 33554433 50331648 67108864 webster; do
    if [ "$n" = webster ]; then in=$WEB; else in=$T/wa-$n; [ -f "$in" ] || python3 -I probes-p/mk64.py "wa-$n" "$in"; fi
    for p in 7 8 9 10 11 12; do
        for t in 4 8; do
            if KW_POLICY=$p KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" c "$in" "$T/f" 2>> "$LOG" &&
               KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" d "$T/f" "$T/b" 2>> "$LOG" &&
               cmp -s "$in" "$T/b"; then
                echo "tsan n=$n policy=$p threads=$t frame=$(wc -c < "$T/f" | tr -d ' ') ok" | tee -a "$LOG"
            else
                echo "tsan n=$n policy=$p threads=$t FAIL" | tee -a "$LOG"; bad=1
            fi
        done
    done
done
grep -c "WARNING: ThreadSanitizer" "$LOG" | sed 's/^/ThreadSanitizer warnings: /' | tee -a "$LOG" || true
rm -f "$T/f" "$T/b" "$T"/wa-*
exit $bad
