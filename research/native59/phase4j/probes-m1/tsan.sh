#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane M1): copy of lane T's probes-t/tsan.sh with threads 2, 4 and 8 (ROUND6.md lane M1 proofs:
# the encoder's threaded paths, the PJM parallel segments in the order buffer's work area, the placed level arrays) and
# $TSAN_FLAGS (e.g. -DP4J_TEST_SCALE -DPJM_SEG_BYTES=4096 for the test-scale build). Lane T's header follows.
# CLAUDE 2026-12-24 (lane T): new file, not Codex code. Proof 5 of ROUND5.md lane T: ThreadSanitizer on the
# in-order (T3) path and the parallel path. Builds cli.c with -fsanitize=thread, makes 32 MiB + 1, 48 MiB and 64 MiB
# inputs (probes-p/mk64.py wa-N: webster + akiyo cut to N bytes), and codes each with policies 8 (lite, in order),
# 9 (mix, blocks at once) and 10 at 4 and 8 threads, then decodes; any TSan report or mismatch fails.
#   sh tsan.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/m1/tsan}
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
cc -O1 -g -fsanitize=thread -std=c11 ${TSAN_FLAGS:-} -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c inverse.c \
   model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
bad=0
for n in ${SIZES:-33554433 50331648 67108864}; do
    [ -f "$T/wa-$n" ] || python3 -I probes-p/mk64.py "wa-$n" "$T/wa-$n"
    for p in 8 9 10; do
        for t in ${THREADS:-2 4 8}; do
            if KW_POLICY=$p KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" c "$T/wa-$n" "$T/f" 2>> "$LOG" &&
               KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" d "$T/f" "$T/b" 2>> "$LOG" &&
               cmp -s "$T/wa-$n" "$T/b"; then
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
