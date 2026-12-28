#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file (probes-r9/tsan_r9.sh for lane SC). ThreadSanitizer on lane SC's command line at
# the thread counts where pack_j()'s CRC thread runs beside the blocks (crc_par: threads > 2 and fewer busy block
# threads than threads, n >= 1 MiB), so that sc_word() reads the CRC thread's raw register after the join:
#   webster (41 MB, two blocks): policy 10 at 3 and 5 threads (busy 2 and 4: crc_par), policy 9 at 3 threads;
#   akiyo_cif.y4m (two blocks): policy 10 at 3 threads;
#   a 70 MiB input (the panel files concatenated: three blocks): policies 9 and 10 at 4 and 8 threads (busy 3 and 6:
#       crc_par), policy 8 at 4 threads (lite codes its blocks in order: no CRC thread);
#   a 130 MiB input (two kwrap segments, the shell's running CRC across them): policy 10 at 4 threads;
# plus the round's usual 4, 8 and 16 threads on webster (policy 10). Each case is coded and decoded at the same thread
# count by the TSan build and compared with the input; any report or mismatch fails. Generated inputs are deleted.
#   sh probes-sc/tsan_sc.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/sc/tsan}
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
nice -n 10 cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c \
   inverse.c model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
awk -F'\t' '{print $4}' "$C/levels-speed-20261216/files.tsv" | while read -r f; do cat "$f"; done > "$T/pool"
head -c 73400320 "$T/pool" > "$T/cat70M"
head -c 136314880 "$T/pool" > "$T/cat130M"
rm -f "$T/pool"
bad=0
run() { # INPUT THREADS POLICIES...
    in=$1; t=$2; shift 2
    for p in "$@"; do
        if KW_POLICY=$p KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" nice -n 10 "$T/p4j-tsan" c "$in" "$T/f" 2>> "$LOG" &&
           KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" nice -n 10 "$T/p4j-tsan" d "$T/f" "$T/b" 2>> "$LOG" &&
           cmp -s "$in" "$T/b"; then
            echo "tsan $(basename "$in") policy=$p threads=$t frame=$(wc -c < "$T/f" | tr -d ' ') ok" | tee -a "$LOG"
        else
            echo "tsan $(basename "$in") policy=$p threads=$t FAIL" | tee -a "$LOG"; bad=$((bad+1))
        fi
        rm -f "$T/f" "$T/b"
    done
}
run "$C/corpus/webster" 3 10 9
run "$C/corpus/webster" 5 10
run "$C/corpus/akiyo_cif.y4m" 3 10
run "$T/cat70M" 4 9 10 8
run "$T/cat70M" 8 10
run "$T/cat130M" 4 10
for t in 4 8 16; do run "$C/corpus/webster" $t 10; done
rm -f "$T/cat70M" "$T/cat130M"
w=$(grep -c "WARNING: ThreadSanitizer" "$LOG" || true)
echo "TSAN-SC failures=$bad warnings=$w" | tee -a "$LOG"
[ $bad = 0 ] && [ "$w" = 0 ]
