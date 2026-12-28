#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, not Codex code. ThreadSanitizer on the guard's paths (lite, policy 8, at 4
# threads; also 8 threads). Copy of probes-r5/tsan_r5.sh with lane RF's inputs: webster (41 MB: the guard says split,
# lane T's in-order path), wa-50331648 (webster + akiyo, 48 MiB: split), share10_33M and share100_48M (newgen.py: the
# guard keeps one block, and lane L's rule then gives one block): both of the guard's answers.
# Each case is coded and decoded at the same thread count; any TSan report or mismatch fails.
#   sh tsan_rf.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
WEB=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/webster
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/rf/tsan}
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c inverse.c \
   model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
bad=0
for n in webster wa-50331648 share10_33M share100_48M; do
    case $n in
        webster) in=$WEB ;;
        wa-*) in=$T/$n; [ -f "$in" ] || python3 -I probes-p/mk64.py "$n" "$in" ;;
        *) in=$T/$n; [ -f "$in" ] || python3 -I probes-rf/newgen.py "$n" "$in" ;;
    esac
    for p in 8; do
        for t in 4 8; do
            if KW_POLICY=$p KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" c "$in" "$T/f" 2>> "$LOG" &&
               KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" d "$T/f" "$T/b" 2>> "$LOG" &&
               cmp -s "$in" "$T/b"; then
                echo "tsan in=$n policy=$p threads=$t frame=$(wc -c < "$T/f" | tr -d ' ') ok" | tee -a "$LOG"
            else
                echo "tsan in=$n policy=$p threads=$t FAIL" | tee -a "$LOG"; bad=1
            fi
        done
    done
done
grep -c "WARNING: ThreadSanitizer" "$LOG" | sed 's/^/ThreadSanitizer warnings: /' | tee -a "$LOG" || true
rm -f "$T/f" "$T/b" "$T"/wa-* "$T"/share*
exit $bad
