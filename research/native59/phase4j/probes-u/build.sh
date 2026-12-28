#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane U): new file, not Codex code. Builds lane U's probe into build/p4j-u/ (git-ignored).
#   sh research/native59/phase4j/probes-u/build.sh [TARGET...]
#     bench  inv_bench_u (native -O3, the bench flags): the pair-walk prototype probes-u/inverse_pair.c against
#            p4j-sf's inverse.c (claude/p4j-sf, c7f28c23), compiled with its entry points renamed old_*
#     fuzz   inv_bench_u at test scale (-DP4J_TEST_SCALE) natively and under ASan+UBSan, and at normal scale under
#            ASan+UBSan; then runs `fuzz` on each (FUZZ_CASES, default 3000)
#   default: bench
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j-u
mkdir -p "$d"
CC=${CC:-cc}
OPT="-O3 -mcpu=native -ffp-contract=off"
SAN="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
REN="-Db4_inverse=old_b4_inverse -Db4_inverse_scratch=old_b4_inverse_scratch -Db4_inverse_heap=old_b4_inverse_heap"
run() { echo "+ $*" >&2; "$@"; }
old() { # FLAGS... -> $d/old_inverse$suffix.o from claude/p4j-sf (c7f28c23)
    git -C "$root" show c7f28c23:research/native59/phase4j/inverse.c > "$d/old_inverse.c"
    # shellcheck disable=SC2086
    run $CC -std=c11 "$@" -I"$here" -I"$root/src" $REN -c "$d/old_inverse.c" -o "$d/old_inverse$suffix.o"
}
build() { # SUFFIX FLAGS...
    suffix=$1; shift
    old "$@"
    run $CC -std=c11 -Wall -Wextra -Werror "$@" -I"$here" -I"$root/src" "$here/probes-u/inv_bench_u.c" "$here/probes-u/inverse_pair.c" \
        "$here/sort.c" "$root/src/algo/par.c" "$d/old_inverse$suffix.o" -lpthread -o "$d/inv_bench_u$suffix"
}
bench() { build "" $OPT; }
# heap: probes-u/heap_u.c (decode heap against b4_decode_heap()/b4_decode_heap_ex(), with and without the release),
# native at both scales and under ASan+UBSan at test scale; files from $HEAP_U_FILES
heap() {
    LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
    for v in n ts san_ts; do
        case $v in n) F="$OPT" ;; ts) F="$OPT -DP4J_TEST_SCALE" ;; san_ts) F="$SAN -DP4J_TEST_SCALE" ;; esac
        # shellcheck disable=SC2086
        run $CC -std=c11 -Wall -Wextra -Wno-unused-function $F -I"$here" -I"$root/src" "$here/probes-u/heap_u.c" $LIBS -o "$d/heap_u_$v"
        FILES=""; [ $v = n ] && FILES=${HEAP_U_FILES:-} # the files at normal scale only (test scale: small inputs)
        # shellcheck disable=SC2086
        run nice -n 10 "$d/heap_u_$v" $FILES > "$d/heap_u_$v.log"
        grep -c ' ok$' "$d/heap_u_$v.log" | sed "s/^/heap_u $v: ok lines: /"
        tail -n 1 "$d/heap_u_$v.log"
    done
}
fuzz() {
    build _ts $OPT -DP4J_TEST_SCALE
    build _san_ts $SAN -DP4J_TEST_SCALE
    build _san $SAN
    run nice -n 10 "$d/inv_bench_u_ts" fuzz 1 "${FUZZ_CASES:-3000}" 70000
    run nice -n 10 "$d/inv_bench_u_san_ts" fuzz 2 "${FUZZ_CASES:-3000}" 70000
    run nice -n 10 "$d/inv_bench_u_san" fuzz 3 "${FUZZ_CASES_BIG:-40}" 3000000
}
for t in ${*:-bench}; do $t; done
