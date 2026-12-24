#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. ThreadSanitizer on the encoder with lane E1's changes
# (ROUND6.md lane E1 proofs: TSan at 2, 4 and 8 threads on the encoder, prefilter ring). Copy of lane R5's
# probes-r5/tsan_r5.sh with other inputs: files whose P5 pre-run takes the ring (blocks of 2 MiB or more, a trial
# policy, prefilter on: fastq, owid_co2.db, AppleGothic, users_noindex, loghub_all) plus webster (sorter team, E1a and
# E1b); policies 9-12 (the trial policies that run P5; 7 and 8 do not reach it at these sizes or take no prefilter),
# threads 2, 4 and 8. Each case is coded and decoded at the same thread count; any TSan report or mismatch fails.
#   sh probes-e1/tsan_e1.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/e1/tsan}
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c inverse.c \
   model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
bad=0
for in in $C/corpus/SRR835775.fastq $C/formats/sqlite/corpus/dev/owid_co2.db \
          $C/formats/fonts/corpus/dev/sys_69071005_AppleGothic.ttf.ttf $C/formats/sqlite/corpus/dev/users_noindex_16k.db \
          $C/corpus/loghub_all.log $C/corpus/webster; do
    for p in ${POLICIES:-9 10 11 12}; do
        for t in 2 4 8; do
            if KW_POLICY=$p KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" nice -n 10 "$T/p4j-tsan" c "$in" "$T/f" 2>> "$LOG" &&
               KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" nice -n 10 "$T/p4j-tsan" d "$T/f" "$T/b" 2>> "$LOG" &&
               cmp -s "$in" "$T/b"; then
                echo "tsan $(basename "$in") policy=$p threads=$t frame=$(wc -c < "$T/f" | tr -d ' ') ok" | tee -a "$LOG"
            else
                echo "tsan $(basename "$in") policy=$p threads=$t FAIL" | tee -a "$LOG"; bad=1
            fi
        done
    done
done
grep -c "WARNING: ThreadSanitizer" "$LOG" | sed 's/^/ThreadSanitizer warnings: /' | tee -a "$LOG" || true
rm -f "$T/f" "$T/b"
exit $bad
