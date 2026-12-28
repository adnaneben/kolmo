#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): copy of probes-r8/tsan_r8.sh for the round-9 integrated tree (scratch folder r9; lane HW
# changed only the fast decoders, reached here by the policy-10 cases at 4-16 threads; nothing else changed).
# CLAUDE 2026-12-26 (lane R8): copy of probes-r7/tsan_r7.sh for the round-8 integrated tree (scratch folder r8; the
# inputs reach round 8's threaded change too: lane IL's pcls_ids() runs on the integer levels of the team sorts of
# webster, akiyo, fastq and the 48 MiB inputs). Otherwise unchanged:
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code. ThreadSanitizer on the round-7 INTEGRATED command line at 4, 8
# and 16 threads (the round's task: "TSan at 4, 8 and 16 threads"). A copy of lane R5's probes-r5/tsan_r5.sh with other
# inputs and thread counts, chosen to reach every threaded path that round 7 touched or sits beside:
#   wa-50331648 (probes-p/mk64.py, 48 MiB): lite's guard (lane GT: rules 1-7 and the whole's trial on the thread team),
#       lite's in-order path, and the parallel path of policies 7, 9-12;
#   webster (41 MB): the guard (try_diff false), the sorter team, lane U's input release, the fused decode;
#   akiyo_cif.y4m: the guard with try_diff true (the halves' two trials at once) and the split frame;
#   SRR835775.fastq: the prefilter ring (E1, GT's seq_cst slot hand-off);
#   pf_e_rand_40M, period1M_48M (the R6 frames verifier's oosgen.py, scratch r6fix/oosgen.py): the ring's lazy mode.
# Each case is coded and decoded at the same thread count; any TSan report or mismatch fails.
#   sh probes-r9/tsan_r9.sh LOG
set -eu
here=$(cd "$(dirname "$0")/.." && pwd); root=$(cd "$here/../../.." && pwd)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
C=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
OOS=/private/tmp/claude-501/s/022577916842/scratchpad/r6fix/oosgen.py
T=${TMP_T:-/private/tmp/claude-501/s/022577916842/scratchpad/r9/tsan}
mkdir -p "$T"
LOG=$1; : > "$LOG"
cd "$here"
cc -O1 -g -fsanitize=thread -std=c11 -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" -I. -I"$root/src" cli.c frame.c sort.c inverse.c \
   model/pjm.c "$root/src/algo/krans.c" "$root/src/algo/par.c" -lpthread -o "$T/p4j-tsan"
[ -f "$T/wa-50331648" ] || python3 -I probes-p/mk64.py wa-50331648 "$T/wa-50331648"
[ -f "$T/pf_e_rand_40M" ] || python3 -I "$OOS" pf_e_rand_40M "$T/pf_e_rand_40M"
[ -f "$T/period1M_48M" ] || python3 -I "$OOS" period1M_48M "$T/period1M_48M"
bad=0
run() { # INPUT POLICIES
    in=$1; shift
    for p in "$@"; do
        for t in 4 8 16; do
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
run "$C/corpus/akiyo_cif.y4m" 8 10
run "$C/corpus/SRR835775.fastq" 9 10
run "$T/pf_e_rand_40M" 8 9
run "$T/period1M_48M" 9
rm -f "$T/f" "$T/b" "$T/wa-50331648" "$T/pf_e_rand_40M" "$T/period1M_48M"
echo "TSAN R9 DONE failures=$bad warnings=$(grep -c 'WARNING: ThreadSanitizer' "$LOG" || true)" | tee -a "$LOG"
[ $bad = 0 ]
