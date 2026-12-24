#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane G2): new file, not Codex code. ThreadSanitizer on the guard's paths, after probes-rf/tsan_rf.sh.
#  1. the command line (cli.c) under TSan, lite (policy 8) at 4 and 8 threads, coded and decoded: webster (the guard says
#     split), rshare1.5_33M (keep: p4j-sf's one block) and held-out ab_ABA_51M;
#  2. probes-g2/guard2.c under TSan: the guard on 4 threads at once (G2_THREADS=4), with the mapping and with the static
#     spare under its mutex (G2_SPARE=1, the path taken when mmap fails): answers must agree.
# Any TSan report or mismatch fails.
#   sh probes-g2/tsan_g2.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
WEB=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/corpus/webster
S=/private/tmp/claude-501/s/022577916842/scratchpad/g2
T=$S/tsan
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c inverse.c \
   model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
sh probes-g2/build_guard2.sh "$T/guard2-tsan" -O1 -g -fsanitize=thread
bad=0
for in in "$WEB" "$S/tune/my_rshare1.5_33M" "$S/held/ab_ABA_51M"; do
    for t in 4 8; do
        if KW_POLICY=8 KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" c "$in" "$T/f" 2>> "$LOG" &&
           KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/p4j-tsan" d "$T/f" "$T/b" 2>> "$LOG" &&
           cmp -s "$in" "$T/b"; then
            echo "tsan cli in=$(basename "$in") policy=8 threads=$t frame=$(wc -c < "$T/f" | tr -d ' ') ok" | tee -a "$LOG"
        else
            echo "tsan cli in=$(basename "$in") policy=8 threads=$t FAIL" | tee -a "$LOG"; bad=1
        fi
    done
    for sp in 0 1; do
        if [ $sp = 1 ]; then e="G2_SPARE=1"; else e="G2_NOSPARE=1"; fi
        if env $e G2_THREADS=4 TSAN_OPTIONS="halt_on_error=1 exitcode=66" "$T/guard2-tsan" "$in" >> "$LOG" 2>&1; then
            echo "tsan guard in=$(basename "$in") threads=4 spare=$sp ok" | tee -a "$LOG"
        else
            echo "tsan guard in=$(basename "$in") threads=4 spare=$sp FAIL" | tee -a "$LOG"; bad=1
        fi
    done
done
grep -c "WARNING: ThreadSanitizer" "$LOG" | sed 's/^/ThreadSanitizer warnings: /' | tee -a "$LOG" || true
rm -f "$T/f" "$T/b"
exit $bad
