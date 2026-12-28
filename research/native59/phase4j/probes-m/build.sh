#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane M): new file, not Codex code. Builds lane M's probes into build/p4j-m/ (git-ignored).
#   sh research/native59/phase4j/probes-m/build.sh [TARGET...]
#     cli    p4j-m: the bench command line (cli.c, default policy B4_PJM_MIX), as build.sh's `cli` builds p4j-r3, in
#            four variants (native, -DP4J_SCALAR, x86-64, x86-64 scalar). Build it from a tree with
#            probes-m/frame-m.patch applied (the patch makes the decoder allocate the compact links).
#     bench  inv_bench: the inverse of this tree against the inverse of commit 7514f1ad (old_b4_inverse), one column
#     tsan   inv_bench under ThreadSanitizer (the ruling-set walk on 2-8 threads)
#     san    inv_bench under ASan + UBSan
#     clitsan  p4j-m-tsan: the command line under ThreadSanitizer (decode at 4 threads; the frame patch applied)
#   default: cli bench
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j-m
mkdir -p "$d"
CC=${CC:-cc}
WRAP=${WRAP:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers}
OPT="-O3 -mcpu=native -ffp-contract=off"
XOPT="-O3 -ffp-contract=off -arch x86_64"
J="$here/frame.c $here/sort.c $here/inverse.c $here/model/pjm.c"
LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
run() { echo "+ $*" >&2; "$@"; }
old() { # FLAGS... -> $d/old_inverse$suffix.o from commit 7514f1ad
    git -C "$root" show 7514f1ad:research/native59/phase4j/inverse.c > "$d/old_inverse.c"
    run $CC -std=c11 "$@" -I"$here" -I"$root/src" -Db4_inverse=old_b4_inverse -c "$d/old_inverse.c" -o "$d/old_inverse$suffix.o"
}
cli() {
    PV="-DP4J_CLI_POLICY=B4_PJM_MIX"
    # shellcheck disable=SC2086
    run $CC $OPT -std=c11 -Wall -Wextra $PV -I"$WRAP" -I"$here" -I"$root/src" "$here/cli.c" $J $LIBS -o "$d/p4j-m"
    # shellcheck disable=SC2086
    run $CC $OPT -std=c11 -Wall -Wextra $PV -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" "$here/cli.c" $J $LIBS -o "$d/p4j-m-scalar"
    # shellcheck disable=SC2086
    run $CC $XOPT -std=c11 -Wall -Wextra $PV -I"$WRAP" -I"$here" -I"$root/src" "$here/cli.c" $J $LIBS -o "$d/p4j-m-x86"
    # shellcheck disable=SC2086
    run $CC $XOPT -std=c11 -Wall -Wextra $PV -DP4J_SCALAR -I"$WRAP" -I"$here" -I"$root/src" "$here/cli.c" $J $LIBS -o "$d/p4j-m-x86-scalar"
}
bench() {
    suffix=""; old $OPT
    run $CC -std=c11 -Wall -Wextra -Werror $OPT -I"$here" -I"$root/src" "$here/probes-m/inv_bench.c" "$here/inverse.c" "$here/sort.c" "$root/src/algo/par.c" "$d/old_inverse.o" -lpthread -o "$d/inv_bench"
}
tsan() {
    F="-O1 -g -fsanitize=thread"
    suffix="_tsan"; old $F
    run $CC -std=c11 -Wall -Wextra $F -I"$here" -I"$root/src" "$here/probes-m/inv_bench.c" "$here/inverse.c" "$here/sort.c" "$root/src/algo/par.c" "$d/old_inverse_tsan.o" -lpthread -o "$d/inv_bench_tsan"
}
san() {
    F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
    suffix="_san"; old $F
    run $CC -std=c11 -Wall -Wextra $F -I"$here" -I"$root/src" "$here/probes-m/inv_bench.c" "$here/inverse.c" "$here/sort.c" "$root/src/algo/par.c" "$d/old_inverse_san.o" -lpthread -o "$d/inv_bench_san"
}
lentest() { # len_test at test scale: native, scalar, ASan+UBSan (FLAGS from $LT_FLAGS appended)
    for v in native scalar san; do
        case $v in native) F="-O2" ;; scalar) F="-O2 -DP4J_SCALAR" ;; san) F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all" ;; esac
        suffix="_lt_$v"; old $F -DP4J_TEST_SCALE
        # shellcheck disable=SC2086
        run $CC -std=c11 -Wall -Wextra -Werror $F -DP4J_TEST_SCALE -I"$here" -I"$root/src" "$here/probes-m/len_test.c" "$here/inverse.c" "$here/sort.c" "$root/src/algo/par.c" "$d/old_inverse_lt_$v.o" -lpthread -o "$d/len_test_$v"
    done
}
clitsan() {
    # shellcheck disable=SC2086
    run $CC -O1 -g -fsanitize=thread -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX -I"$WRAP" -I"$here" -I"$root/src" "$here/cli.c" $J $LIBS -o "$d/p4j-m-tsan"
}
for t in ${*:-cli bench}; do $t; done
