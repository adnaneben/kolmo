#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-17: new file, not Codex code. Builds and runs phase4j's checks (lane A, "same bytes, faster").
# Nothing here links a libsais- or libbsc-derived file: only phase4j's and phase4b's own sources, Kolmo's
# KRANS (src/algo/krans.c), the parallel helper (src/algo/par.c) and the independence test inputs/oracle.
# Binaries go to build/p4j/ (git-ignored). Instruction counts and sizes only; nothing here is a timing tool.
#
#   sh research/native59/phase4j/build.sh [TARGET...]
#     equiv     equiv_test: fast sorter and run coder against Codex's phase4b/sort.c and phase4b/runs.h, built
#               natively (NEON on arm64), with -DP4J_SCALAR, with -fsanitize=address,undefined, and for x86-64
#               (SSE2 and scalar; run under Rosetta on an arm64 Mac) when the compiler can target it.
#               CLAUDE 2026-12-17 (lane B): equiv_test part 4 also links Codex's phase4b/frame.c and inverse.c
#               (entry points renamed ref_b4_*) and decodes phase4j's B4_TRIAL frames with them
#               CLAUDE 2026-12-17 (lane C): part 5 (P4J1 frames, sampled rows, damaged frames) runs in every
#               build, and again in a twin of every build with -DP4J_TEST_SCALE (multi-block and 16-row frames
#               from small inputs)
#     suite     Codex's phase4b/frame_test.c linked against phase4j: frame rows compared with Codex's committed
#               evidence (phase4b/evidence/final-threads.csv), native and -DP4J_SCALAR
#     ttest     Codex's phase4b/transform_test.c (exhaustive binary strings 0..15 bytes) against phase4j's sorter
#               CLAUDE 2026-12-24 (lane R5): plus transform_big.c (Codex's large ramps without the layout assertion)
#     heap      Codex's frame_test.c with -DCHECK_HEAP and heap_check.c: peak codec heap <= b4_*_heap() bounds;
#               CLAUDE 2026-12-17 (lane B): plus trial_heap.c, the same check for policy B4_TRIAL (generated
#               inputs, and the files in $TRIAL_HEAP_FILES when set)
#               CLAUDE 2026-12-23 (lane SF): plus trial_heap.c's two_blocks: a 70 MiB word text (two blocks of 35
#               MiB), policies 7-12, decoded at 1-4 threads, peak <= b4_decode_heap(); and its test-scale twin
#               (four blocks of 256 KB). p4j-s failed it at 2 and 3 threads (lanes/SF.md)
#               CLAUDE 2026-12-25 (lane R7C): the guard's mappings (G2Mem, the team's rule-7 table) are counted too,
#               and trial_heap_trip (1 GiB over-allocated in every guard mapping) must fail: the negative control
#               CLAUDE 2026-12-24 (lane RF): plus exheap.c: b4_unpack_ex() with the input release (lane U) within
#               b4_decode_heap() at 1-4 threads, policies 7-12, 48 and 70 MiB two-block frames; and its test-scale twin
#     cli       p4j-a (the bench command line, bench/wrappers/p4b1.c + kwrap.h, compiled against phase4j) in the
#               native, scalar, x86-64 SSE2 and x86-64 scalar variants, plus the reference p4b1 from phase4b
#               with the same flags, all into build/p4j/ (the bench copy is a separate, explicit cp);
#               CLAUDE 2026-12-17 (lane B): and p4j-b (cli.c: default policy B4_TRIAL) in the same four variants
#     damage    (lane C) damage_test.c under ASan+UBSan on the files in $DAMAGE_FILES (not part of the default)
#               CLAUDE 2026-12-17 (lane E): for every policy in $DAMAGE_POLICIES (default "7 8 9 10 11 12": the
#               P4J1 run coder and the five PJM policies)
#               CLAUDE 2026-12-23 (lane SF): plus a generated 2.6 MB input (damage_inputs.py, column above the
#               one-thread walk's 2 MiB) and damage_rows.c (damaged sampled rows, every frame must be refused)
#     walk1     CLAUDE 2026-12-25 (lane R7C): walk1_test.c, the one-thread walk's link mode 1 reached by PJM frames
#               (policies 8-12 and 7) through the released decode; not part of the default
#     longrun   CLAUDE 2026-12-17 (lane F): longrun_test.c, native and ASan+UBSan: long runs through every mode and
#               policy 7-12 (not part of the default; see the function below)
#   CLAUDE 2026-12-17 (lane E): every equiv_test build also links model/pjm.c ($PJM) and runs part 6 (P4J2 frames,
#   the PJM policies 8-12); `cli` also builds p4j-e (cli.c with default policy B4_PJM_MIX; KW_POLICY=7..12 select
#   the run coder or a PJM preset) in the same four variants.
#   default: all of them, in that order. Each run target stops at the first failure (set -e).
set -eu
cd "$(dirname "$0")"
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
b=$root/research/native59/phase4b
d=$root/build/p4j
WRAP=${WRAP:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers}
mkdir -p "$d"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) NATIVE="-mcpu=native"; X86="-arch x86_64" ;;
    *)            NATIVE="-march=native"; X86="" ;;
esac
# Same optimisation flags as bench/build_candidates.sh uses for p4b1 (the stock Makefile's flags on this host).
OPT="-O3 $NATIVE -ffp-contract=off"
STD="-std=c11 -Wall -Wextra -Werror"
INC="-I$here -I$root/src -I$root/tests/independence"
LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
# CLAUDE 2026-12-17 (lane E): model/pjm.c (lane D's PJM, the column coder of P4J2 frames) is part of the frame
J="$here/frame.c $here/sort.c $here/inverse.c $here/model/pjm.c"
PJM="$here/model/pjm.c"
# CLAUDE 2026-12-17 (lane F): the test programs that link the frame (equiv, damage, longrun) are built with the
# encoder self-check (frame.c, P4J_SELFCHECK: every frame b4_pack() writes is decoded at once and compared, abort
# on a mismatch). The bench binaries (cli) are not; p4j-f-check is the bench command line with it, for checks.
SELFCHECK="-DP4J_SELFCHECK"
run() { echo "+ $*" >&2; "$@"; }

# reference sorter: Codex's phase4b/sort.c with its two entry points renamed, so that it links beside ours
refsort() { # FLAGS... -> $d/ref_sort$suffix.o, and (CLAUDE 2026-12-17, lane B) $d/ref_frame$suffix.o, $d/ref_inverse$suffix.o
    run $CC $STD "$@" -I"$b" -Db4_sa=ref_b4_sa -Db4_forward=ref_b4_forward -c "$b/sort.c" -o "$d/ref_sort$suffix.o"
    # CLAUDE 2026-12-17 (lane B): Codex's frame and inverse with every entry point renamed (ref_b4_*), so that
    # equiv_test part 4 can decode phase4j's B4_TRIAL frames with the original P4B1 decoder in the same binary.
    REN="-Db4_sa=ref_b4_sa -Db4_forward=ref_b4_forward -Db4_inverse=ref_b4_inverse -Db4_bound=ref_b4_bound"
    REN="$REN -Db4_encode_heap=ref_b4_encode_heap -Db4_decode_heap=ref_b4_decode_heap -Db4_pack=ref_b4_pack"
    REN="$REN -Db4_unpack=ref_b4_unpack -Db4_pack_limited=ref_b4_pack_limited -Db4_unpack_limited=ref_b4_unpack_limited -Dkolmo_crc32c=ref_kolmo_crc32c"
    run $CC $STD "$@" -I"$b" -I"$root/src" $REN -c "$b/frame.c" -o "$d/ref_frame$suffix.o"
    run $CC $STD "$@" -I"$b" -I"$root/src" $REN -c "$b/inverse.c" -o "$d/ref_inverse$suffix.o"
}
equiv() {
    suffix=""; refsort $OPT
    run $CC $STD $OPT $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort.o" "$d/ref_frame.o" "$d/ref_inverse.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv"
    run $CC $STD -DP4J_TEST_SCALE $OPT $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort.o" "$d/ref_frame.o" "$d/ref_inverse.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_ts"
    suffix="_scalar"; refsort $OPT
    run $CC $STD $OPT -DP4J_SCALAR $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_scalar.o" "$d/ref_frame_scalar.o" "$d/ref_inverse_scalar.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_scalar"
    run $CC $STD -DP4J_TEST_SCALE $OPT -DP4J_SCALAR $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_scalar.o" "$d/ref_frame_scalar.o" "$d/ref_inverse_scalar.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_scalar_ts"
    SAN="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
    suffix="_san"; refsort $SAN
    run $CC $STD $SAN $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_san.o" "$d/ref_frame_san.o" "$d/ref_inverse_san.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_san"
    run $CC $STD -DP4J_TEST_SCALE $SAN $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_san.o" "$d/ref_frame_san.o" "$d/ref_inverse_san.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_san_ts"
    suffix="_san_scalar"; refsort $SAN
    run $CC $STD $SAN -DP4J_SCALAR $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_san_scalar.o" "$d/ref_frame_san_scalar.o" "$d/ref_inverse_san_scalar.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_san_scalar"
    run $CC $STD -DP4J_TEST_SCALE $SAN -DP4J_SCALAR $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_san_scalar.o" "$d/ref_frame_san_scalar.o" "$d/ref_inverse_san_scalar.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_san_scalar_ts"
    # CLAUDE 2026-12-17 (lane C): each equiv binary has a twin *_ts built with -DP4J_TEST_SCALE (P4J1 sizes
    # shrunk, see equiv_test.c part 5); the twin runs part 5 only (0 cases for parts 1-4).
    for e in equiv equiv_scalar equiv_san equiv_san_scalar; do
        run nice -n 10 "$d/$e"
        run nice -n 10 "$d/${e}_ts" 0 20261217 0 400
    done
    if [ -n "$X86" ]; then
        # x86-64 baseline (SSE2, no -march=native: this host is arm64)
        XOPT="-O3 -ffp-contract=off $X86"
        suffix="_x86"; refsort $XOPT
        run $CC $STD $XOPT $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_x86.o" "$d/ref_frame_x86.o" "$d/ref_inverse_x86.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_x86"
        run $CC $STD -DP4J_TEST_SCALE $XOPT $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_x86.o" "$d/ref_frame_x86.o" "$d/ref_inverse_x86.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_x86_ts"
        run $CC $STD $XOPT -DP4J_SCALAR $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_x86.o" "$d/ref_frame_x86.o" "$d/ref_inverse_x86.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_x86_scalar"
        run $CC $STD -DP4J_TEST_SCALE $XOPT -DP4J_SCALAR $INC $SELFCHECK equiv_test.c sort.c inverse.c frame.c "$PJM" "$root/src/algo/krans.c" "$d/ref_sort_x86.o" "$d/ref_frame_x86.o" "$d/ref_inverse_x86.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_x86_scalar_ts"
        for e in equiv_x86 equiv_x86_scalar; do
            run nice -n 10 "$d/$e"
            run nice -n 10 "$d/${e}_ts" 0 20261217 0 400
        done
    fi
}
suite() {
    run $CC $STD $OPT $INC $J $LIBS "$root/tests/independence/inputs.c" "$b/frame_test.c" -o "$d/suite"
    run $CC $STD $OPT -DP4J_SCALAR $INC $J $LIBS "$root/tests/independence/inputs.c" "$b/frame_test.c" -o "$d/suite_scalar"
    for s in suite suite_scalar; do
        run nice -n 10 "$d/$s" > "$d/$s.csv"
        # Codex's committed rows, without the two 'large' cases this run leaves out (as in understand/p4b.md 2)
        sed '/^zero:16777217,/,$d' "$b/evidence/final-threads.csv" | cmp - "$d/$s.csv"
        echo "$s: frame rows identical to phase4b/evidence/final-threads.csv"
    done
}
ttest() {
    run $CC $STD $OPT $INC sort.c inverse.c "$root/src/algo/par.c" "$root/tests/independence/oracle.c" "$b/transform_test.c" -lpthread -o "$d/ttest"
    run nice -n 10 "$d/ttest"
    # CLAUDE 2026-12-24 (lane R5): and "ttest big" as phase4j can pass it: transform_big.c runs Codex's five large
    # ramps (16 MiB - 1 to 128 MiB) at Codex's thread counts and at 1 and 4, with every behavioural check of
    # transform_test.c's large() (column, sampled rows, inverse, inverse in place) but without its white-box
    # assertion a[rows[0]] == a[0] on P4B1's work-array layout, which phase4j's inverse has not kept since lane M
    # (`ttest big` aborts there at p4j-m, p4j-r4g, p4j-s and p4j-sf; lanes/R5.md). About 1.2 GB of memory.
    run $CC $STD $OPT $INC transform_big.c sort.c inverse.c "$root/src/algo/par.c" -lpthread -o "$d/transform_big"
    run nice -n 10 "$d/transform_big"
}
heap() {
    run $CC $STD $OPT -DCHECK_HEAP -Wno-unused-function $INC heap_check.c $LIBS "$root/tests/independence/inputs.c" "$b/frame_test.c" -o "$d/heap"
    run nice -n 10 "$d/heap" > "$d/heap-frames.csv" 2> "$d/heap.log"
    sed '/^zero:16777217,/,$d' "$b/evidence/final-threads.csv" | cmp - "$d/heap-frames.csv"
    echo "heap: every frame within its bound ($(grep -c , "$d/heap.log") probes); frames identical to Codex's evidence"
    tail -n 1 "$d/heap.log"
    # CLAUDE 2026-12-17 (lane B): the B4_TRIAL bound
    run $CC $STD $OPT -Wno-unused-function $INC trial_heap.c $LIBS -o "$d/trial_heap"
    # shellcheck disable=SC2086
    run nice -n 10 "$d/trial_heap" ${TRIAL_HEAP_FILES:-} > "$d/trial_heap.log"
    # CLAUDE 2026-12-23 (lane SF): trial_heap.log now also holds two_blocks lines (a 70 MiB word text, two blocks,
    # policies 7-12, decoded at 1-4 threads: the multi-block bound of lanes/S-verify-*.md finding 1)
    grep -c '^two_blocks.* ok$' "$d/trial_heap.log" | sed 's/^/two_blocks (normal scale): ok lines: /'
    tail -n 1 "$d/trial_heap.log"
    # CLAUDE 2026-12-25 (lane R7C): lite's split guard maps G2Mem and (threads > 1) rule 7's table through P4J_G2_MAP,
    # which heap_check.c now counts (lanes/R7-verify-review.md F4): the count must be above 0 (the guard ran on
    # two_blocks' 48 MiB lite input), and a deliberate over-allocation of 1 GiB in every guard mapping (HP_G2_EXTRA,
    # never touched) must make the check FAIL on lite at its first thread count: the test can fail, and sees the guard.
    grep '^trial_heap: guard mappings counted: [1-9]' "$d/trial_heap.log"
    run $CC $STD $OPT -DHP_G2_EXTRA='((size_t)1<<30)' -Wno-unused-function $INC trial_heap.c $LIBS -o "$d/trial_heap_trip"
    if TRIAL_HEAP_TWO=lite nice -n 10 "$d/trial_heap_trip" > "$d/trial_heap_trip.log"; then
        echo "trial_heap_trip: the over-allocated guard was NOT caught" >&2; exit 1
    fi
    grep -q '^two_blocks_enc policy=8 .* FAIL$' "$d/trial_heap_trip.log" || { echo "trial_heap_trip: no lite FAIL line" >&2; exit 1; }
    grep '^two_blocks_enc policy=8 .* FAIL$' "$d/trial_heap_trip.log" | sed 's/^/negative control (expected FAIL): /'
    # CLAUDE 2026-12-23 (lane SF): and its P4J_TEST_SCALE twin, the two-block check only (1 MB, four blocks of 256 KB)
    run $CC $STD $OPT -DP4J_TEST_SCALE -Wno-unused-function $INC trial_heap.c $LIBS -o "$d/trial_heap_ts"
    TRIAL_HEAP_TWO=only run nice -n 10 "$d/trial_heap_ts" > "$d/trial_heap_ts.log"
    tail -n 1 "$d/trial_heap_ts.log"
    # CLAUDE 2026-12-24 (lane RF): b4_unpack_ex() WITH the input release (lane U) against b4_decode_heap(), as
    # b4_unpack() above: exheap.c (R5-verify-review's test, finding 3), normal scale with the 48 and 70 MiB two-block
    # frames ("big"), and its P4J_TEST_SCALE twin (2-4 blocks of 256 KB). Every line must end in "ok".
    run $CC $STD $OPT -Wno-unused-function $INC exheap.c $LIBS -o "$d/exheap"
    run nice -n 10 "$d/exheap" big > "$d/exheap.log"
    if grep -v ' ok$' "$d/exheap.log" | grep -v '^exheap:' >&2; then echo "exheap: FAIL" >&2; exit 1; fi
    tail -n 1 "$d/exheap.log"
    run $CC $STD $OPT -DP4J_TEST_SCALE -Wno-unused-function $INC exheap.c $LIBS -o "$d/exheap_ts"
    run nice -n 10 "$d/exheap_ts" > "$d/exheap_ts.log"
    if grep -v ' ok$' "$d/exheap_ts.log" | grep -v '^exheap:' >&2; then echo "exheap: FAIL" >&2; exit 1; fi
    tail -n 1 "$d/exheap_ts.log"
}
cli() {
    W="$WRAP/p4b1.c"
    run $CC $OPT -std=c11 -Wall -Wextra -I"$WRAP" -I"$here" -I"$root/src" "$W" $J $LIBS -o "$d/p4j-a"
    run $CC $OPT -std=c11 -Wall -Wextra -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" "$W" $J $LIBS -o "$d/p4j-a-scalar"
    run $CC $OPT -std=c11 -Wall -Wextra -I"$WRAP" -I"$b" -I"$root/src" "$W" "$b/frame.c" "$b/sort.c" "$b/inverse.c" $LIBS -o "$d/p4b1-ref"
    if [ -n "$X86" ]; then
        XOPT="-O3 -ffp-contract=off $X86"
        run $CC $XOPT -std=c11 -Wall -Wextra -I"$WRAP" -I"$here" -I"$root/src" "$W" $J $LIBS -o "$d/p4j-a-x86"
        run $CC $XOPT -std=c11 -Wall -Wextra -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" "$W" $J $LIBS -o "$d/p4j-a-x86-scalar"
    fi
    # CLAUDE 2026-12-17 (lane B): p4j-b = phase4j with the command-line adapter cli.c (default policy B4_TRIAL,
    # KW_POLICY=0..6 selects another); still the coordinator's kwrap.h shell from $WRAP
    # CLAUDE 2026-12-17 (lane C): cli.c's default is now B4_P4J; p4j-b keeps B4_TRIAL with -DP4J_CLI_POLICY=6,
    # and p4j-c (default B4_P4J, the P4J1 frame) is built in the same four variants.
    # CLAUDE 2026-12-17 (lane E): and p4j-e, default policy B4_PJM_MIX (9)
    # CLAUDE 2026-12-17 (lane F): and p4j-f (lane F's fixed run coder, default policy B4_PJM_MIX as p4j-e), plus
    # p4j-f-check: p4j-f with the encoder self-check (-DP4J_SELFCHECK), native only, not for measurements
    run $CC $OPT -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX $SELFCHECK -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-f-check"
    # CLAUDE 2026-12-17 (lane I): and p4j-i (lane I's frame decisions, default policy B4_PJM_MIX), same four variants
    # CLAUDE 2026-12-17 (lane R2): and p4j-r2 (lanes G, H and I merged; default policy B4_PJM_MIX). The older
    # names are kept for the build commands, but every variant is now built from the merged sources.
    # CLAUDE 2026-12-18 (lane L): and p4j-l (lane L's frame; default policy B4_PJM_MIX), plus p4j-l-prof: the stage
    # profiler build (-DP4J_PROF, prof.h; one PROF line per encoder stage on stderr; measurements only, native)
    run $CC $OPT -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX -DP4J_PROF -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-l-prof"
    # CLAUDE 2026-12-18 (lane R3): and p4j-r3 (lanes K, L and J merged; default policy B4_PJM_MIX). Every name in
    # the list was built from the same merged sources, so the default list is now r3 alone (4 builds instead of 28);
    # CLI_NAMES="b c e f i r2 l j k r3" builds the old names too (b: B4_TRIAL, c: B4_P4J, the rest B4_PJM_MIX).
    # CLAUDE 2026-12-18 (lane P): and p4j-p (lane P's frame on top of r3; default policy B4_PJM_MIX). Was: the
    # default list r3 alone; the r3 build is kept because bench/bin/p4j-r3 is the reference lane P compares with.
    # CLAUDE 2026-12-18 (lane R4): the default list is now r4 alone (lanes N, P, M with its frame patch, and Q
    # merged; default policy B4_PJM_MIX). Was "r3 p": every name is built from the same merged sources, so r3 and p
    # would only be copies of r4; CLI_NAMES="r3 p r4" still builds them under those names.
    # CLAUDE 2026-12-24 (lane U): cli.c now includes kwrap_p4j.h from this folder ($here, before $WRAP: the decoder
    # releases the compressed input after phase 1); CLI_NAMES=u builds p4j-u. kwrap.h from $WRAP is no longer used.
    for v in ${CLI_NAMES:-r4}; do
        PV="-DP4J_CLI_POLICY=B4_PJM_MIX"; [ $v = b ] && PV="-DP4J_CLI_POLICY=6"; [ $v = c ] && PV=""
        run $CC $OPT -std=c11 -Wall -Wextra $PV -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-$v"
        run $CC $OPT -std=c11 -Wall -Wextra $PV -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-$v-scalar"
        if [ -n "$X86" ]; then
            run $CC $XOPT -std=c11 -Wall -Wextra $PV -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-$v-x86"
            run $CC $XOPT -std=c11 -Wall -Wextra $PV -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-$v-x86-scalar"
        fi
    done
}
# CLAUDE 2026-12-17 (lane C): damaged P4J1 frames of real files ($DAMAGE_FILES), under ASan+UBSan, in the normal
# build and in the -DP4J_TEST_SCALE build (several blocks per file)
damage() {
    SAN="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
    run $CC $STD $SAN $INC $SELFCHECK damage_test.c $J $LIBS -o "$d/damage_san"
    run $CC $STD $SAN -DP4J_TEST_SCALE $INC $SELFCHECK damage_test.c $J $LIBS -o "$d/damage_san_ts"
    # CLAUDE 2026-12-23 (lane SF): plus a generated 2.6 MB input (damage_inputs.py) whose column is above the
    # one-thread multi-start walk's 2 MiB, so that the normal build's one-thread decodes take that walk at full scale
    # (lane S's three damage files are all smaller; lanes/S-verify-equiv.md nit)
    [ -f "$d/damage-walk-2600k" ] || run python3 -I "$here/damage_inputs.py" "$d/damage-walk-2600k"
    DF="${DAMAGE_FILES:?set DAMAGE_FILES} $d/damage-walk-2600k"
    # CLAUDE 2026-12-17 (lane E): one run per policy (damage_test -p)
    for p in ${DAMAGE_POLICIES:-7 8 9 10 11 12}; do
        # shellcheck disable=SC2086
        run nice -n 10 "$d/damage_san" -p $p -n ${DAMAGE_FLIPS:-200} $DF
        # shellcheck disable=SC2086
        run nice -n 10 "$d/damage_san_ts" -p $p -n ${DAMAGE_FLIPS:-200} $DF
    done
    # CLAUDE 2026-12-23 (lane SF): damaged SAMPLED ROWS (damage_rows.c, lane S's equivalence check 5b, now permanent):
    # every stored row of every column block bit-flipped (kept in 1..m), +-1, random, set to the primary row's
    # value, swapped with the next; CRC recomputed; decoded at 1 and 4 threads; every frame must be refused. Normal
    # build on the generated 2.6 MB input (the walk at full scale), test-scale build on its first 600,000 bytes
    # (three blocks, the walk in each), policies $DAMAGE_ROWS_POLICIES (default 7 9 10: the run coder, mix, fast).
    head -c 600000 "$d/damage-walk-2600k" > "$d/damage-walk-600k"
    run $CC $STD $SAN $INC damage_rows.c $J $LIBS -o "$d/damage_rows_san"
    run $CC $STD $SAN -DP4J_TEST_SCALE $INC damage_rows.c $J $LIBS -o "$d/damage_rows_san_ts"
    for p in ${DAMAGE_ROWS_POLICIES:-7 9 10}; do
        run nice -n 10 "$d/damage_rows_san" -p $p "$d/damage-walk-2600k"
        run nice -n 10 "$d/damage_rows_san_ts" -p $p "$d/damage-walk-600k"
    done
}
# CLAUDE 2026-12-17 (lane F): long runs (lanes/E-verify.md finding 1). longrun_test.c built with the self-check and
# the test hooks (forced block modes), natively and under ASan+UBSan; each runs the run-coder unit tests, the frame
# matrix (run lengths 2^23-1, 2^23, 2^23+1, 2^24+5, 2^25 x modes x policies 7-12 x threads 1 and 4) and the
# verifier's two inputs (written by longrun_inputs.py into build/p4j/longrun-inputs). LR_LENGTHS / LR_POLICIES
# narrow the matrix (longrun_test.c).
longrun() {
    run $CC $STD $OPT $SELFCHECK -DP4J_TEST_HOOKS $INC longrun_test.c $J $LIBS -o "$d/longrun"
    SAN="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
    run $CC $STD $SAN $SELFCHECK -DP4J_TEST_HOOKS $INC longrun_test.c $J $LIBS -o "$d/longrun_san"
    mkdir -p "$d/longrun-inputs"
    [ -f "$d/longrun-inputs/motif-40M" ] || run python3 -I "$here/longrun_inputs.py" "$d/longrun-inputs"
    for e in longrun longrun_san; do
        run nice -n 10 "$d/$e" frames "$d/longrun-inputs/dr-b" "$d/longrun-inputs/motif-40M" > "$d/$e.log"
        grep -v '^U2 [ab]' "$d/$e.log" | grep -v '^F ' | tail -n 12
    done
}
# CLAUDE 2026-12-25 (lane R7C): walk1_test.c (lanes/R7-verify-frames.md nit 2): PJM frames (policies 8-12, and 7) whose
# one-thread released decode walks lane DW's mode 1 (plain links above 2^24 rows); exact decodes, damaged rows refused.
# Normal scale only (no test-scale frame can reach mode 1: see the file's header). About 2.5 minutes.
walk1() {
    run $CC $STD $OPT -Wno-unused-function $INC walk1_test.c $LIBS -o "$d/walk1"
    run nice -n 10 "$d/walk1"
}
[ $# -gt 0 ] || set -- equiv suite ttest heap cli
for t in "$@"; do "$t"; done
echo "phase4j build.sh: $* done"
