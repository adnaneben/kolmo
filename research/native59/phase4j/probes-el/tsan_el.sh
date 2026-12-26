#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane EL): new file, not Codex code. ThreadSanitizer on lane EL's command line at 2, 4 and 8 threads
# (plan/ROUND8.md lane EL: "TSan on the encoder at 2, 4 and 8 threads"). A copy of lane R7's probes-r7/tsan_r7.sh with
# other thread counts and the inputs that reach the PJM encoder's threaded paths (pjm_enc_t: segments of one block on
# several threads; several blocks at once) in every preset seg_run_enc() serves and in strong:
#   wa-50331648 (probes-p/mk64.py, 48 MiB): every policy 7-12, lite's guard trials on the team;
#   webster (41 MB), akiyo_cif.y4m, SRR835775.fastq: lite, mix and fast (one or several blocks, many segments).
# Each case is coded and decoded at the same thread count; any TSan report or mismatch fails.
#   sh probes-el/tsan_el.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/el/tsan}
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c inverse.c \
   model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
[ -f "$T/wa-50331648" ] || python3 -I probes-p/mk64.py wa-50331648 "$T/wa-50331648"
bad=0
run() { # INPUT POLICIES
    in=$1; shift
    for p in "$@"; do
        for t in 2 4 8; do
            if KW_POLICY=$p KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" nice -n 10 "$T/p4j-tsan" c "$in" "$T/f" 2>> "$LOG" &&
               KW_THREADS=$t TSAN_OPTIONS="halt_on_error=1 exitcode=66" nice -n 10 "$T/p4j-tsan" d "$T/f" "$T/b" 2>> "$LOG" &&
               cmp -s "$in" "$T/b"; then
                echo "tsan $(basename "$in") policy=$p threads=$t frame=$(wc -c < "$T/f" | tr -d ' ') ok" | tee -a "$LOG"
            else
                echo "tsan $(basename "$in") policy=$p threads=$t FAIL" | tee -a "$LOG"; bad=$((bad+1))
            fi
        done
    done
}
run "$T/wa-50331648" 7 8 9 10 11 12
run "$C/corpus/webster" 8 9 10
run "$C/corpus/akiyo_cif.y4m" 8 9 10
run "$C/corpus/SRR835775.fastq" 8 9 10
rm -f "$T/f" "$T/b" "$T/wa-50331648"
echo "TSAN EL DONE failures=$bad warnings=$(grep -c 'WARNING: ThreadSanitizer' "$LOG" || true)" | tee -a "$LOG"
[ $bad = 0 ]
