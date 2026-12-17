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
#     suite     Codex's phase4b/frame_test.c linked against phase4j: frame rows compared with Codex's committed
#               evidence (phase4b/evidence/final-threads.csv), native and -DP4J_SCALAR
#     ttest     Codex's phase4b/transform_test.c (exhaustive binary strings 0..15 bytes) against phase4j's sorter
#     heap      Codex's frame_test.c with -DCHECK_HEAP and heap_check.c: peak codec heap <= b4_*_heap() bounds;
#               CLAUDE 2026-12-17 (lane B): plus trial_heap.c, the same check for policy B4_TRIAL (generated
#               inputs, and the files in $TRIAL_HEAP_FILES when set)
#     cli       p4j-a (the bench command line, bench/wrappers/p4b1.c + kwrap.h, compiled against phase4j) in the
#               native, scalar, x86-64 SSE2 and x86-64 scalar variants, plus the reference p4b1 from phase4b
#               with the same flags, all into build/p4j/ (the bench copy is a separate, explicit cp);
#               CLAUDE 2026-12-17 (lane B): and p4j-b (cli.c: default policy B4_TRIAL) in the same four variants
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
J="$here/frame.c $here/sort.c $here/inverse.c"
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
    run $CC $STD $OPT $INC equiv_test.c sort.c inverse.c frame.c "$root/src/algo/krans.c" "$d/ref_sort.o" "$d/ref_frame.o" "$d/ref_inverse.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv"
    suffix="_scalar"; refsort $OPT
    run $CC $STD $OPT -DP4J_SCALAR $INC equiv_test.c sort.c inverse.c frame.c "$root/src/algo/krans.c" "$d/ref_sort_scalar.o" "$d/ref_frame_scalar.o" "$d/ref_inverse_scalar.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_scalar"
    SAN="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
    suffix="_san"; refsort $SAN
    run $CC $STD $SAN $INC equiv_test.c sort.c inverse.c frame.c "$root/src/algo/krans.c" "$d/ref_sort_san.o" "$d/ref_frame_san.o" "$d/ref_inverse_san.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_san"
    suffix="_san_scalar"; refsort $SAN
    run $CC $STD $SAN -DP4J_SCALAR $INC equiv_test.c sort.c inverse.c frame.c "$root/src/algo/krans.c" "$d/ref_sort_san_scalar.o" "$d/ref_frame_san_scalar.o" "$d/ref_inverse_san_scalar.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_san_scalar"
    run nice -n 10 "$d/equiv"
    run nice -n 10 "$d/equiv_scalar"
    run nice -n 10 "$d/equiv_san"
    run nice -n 10 "$d/equiv_san_scalar"
    if [ -n "$X86" ]; then
        # x86-64 baseline (SSE2, no -march=native: this host is arm64)
        XOPT="-O3 -ffp-contract=off $X86"
        suffix="_x86"; refsort $XOPT
        run $CC $STD $XOPT $INC equiv_test.c sort.c inverse.c frame.c "$root/src/algo/krans.c" "$d/ref_sort_x86.o" "$d/ref_frame_x86.o" "$d/ref_inverse_x86.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_x86"
        run $CC $STD $XOPT -DP4J_SCALAR $INC equiv_test.c sort.c inverse.c frame.c "$root/src/algo/krans.c" "$d/ref_sort_x86.o" "$d/ref_frame_x86.o" "$d/ref_inverse_x86.o" "$root/src/algo/par.c" -lpthread -o "$d/equiv_x86_scalar"
        run nice -n 10 "$d/equiv_x86"
        run nice -n 10 "$d/equiv_x86_scalar"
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
    tail -n 1 "$d/trial_heap.log"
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
    run $CC $OPT -std=c11 -Wall -Wextra -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-b"
    run $CC $OPT -std=c11 -Wall -Wextra -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-b-scalar"
    if [ -n "$X86" ]; then
        run $CC $XOPT -std=c11 -Wall -Wextra -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-b-x86"
        run $CC $XOPT -std=c11 -Wall -Wextra -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" cli.c $J $LIBS -o "$d/p4j-b-x86-scalar"
    fi
}
[ $# -gt 0 ] || set -- equiv suite ttest heap cli
for t in "$@"; do "$t"; done
echo "phase4j build.sh: $* done"
