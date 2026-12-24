#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane E1): new file, not Codex code. Builds lane E1's sorter probes into build/p4j/ (lane V's
# probes-v/vab.c harness, with the base and the new sorter compiled with DIFFERENT flags, which probes-v/build.sh
# cannot do):
#   vab_e1      probes-v/vab.c: this tree's sort.c (flags $NEW_FLAGS) against the base sorter (sort.c of $E1_BASE,
#               default claude/p4j-r6p0 = 8cd0cc35, entry points renamed v0_*, plain flags): `vab_e1 check T FILE...`
#               (suffix array, column and rows equal) and `vab_e1 time REPS T FILE...` (alternated, min of REPS)
#   vab_e1_tiny the same with lane K's tiny windows (-DK_MIN=64 -DK_MINW=16 -DK_WIN=256) in BOTH sorters
#   vab_e1_tsan vab_e1_tiny under ThreadSanitizer;  vab_e1_asan: under ASan+UBSan
#   ringtest, ringtest_tsan: probes-e1/ringtest.c (the prefilter ring of copy.h against reduce_step())
# Name suffix in $SA_SUFFIX. Development hints only, not timing.
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j
mkdir -p "$d/e1base"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
OPT="-O3 $NATIVE -ffp-contract=off"
W="-std=c11 -Wall -Wextra -Werror"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
NF=${NEW_FLAGS:-}
S=${SA_SUFFIX:-}
BASE=${E1_BASE:-8cd0cc35}
git -C "$here" show "$BASE:research/native59/phase4j/sort.c" > "$d/e1base/sort.c"
REN="-Db4_sa=v0_b4_sa -Db4_forward=v0_b4_forward -Db4_forward_col=v0_b4_forward_col -Db4_sort_par_heap=v0_b4_sort_par_heap"
TINY="-DK_MIN=64 -DK_MINW=16 -DK_WIN=256"
for t in ${*:-vab_e1 vab_e1_tiny}; do
  case $t in
    # shellcheck disable=SC2086
    vab_e1) $CC $OPT $W $INC $REN -c "$d/e1base/sort.c" -o "$d/e1base/sort$S.o"
         $CC $OPT $NF $W $INC probes-v/vab.c sort.c "$d/e1base/sort$S.o" $PAR -o "$d/vab_e1$S" ;;
    # shellcheck disable=SC2086
    vab_e1_tiny) $CC $OPT $W $TINY $INC $REN -c "$d/e1base/sort.c" -o "$d/e1base/sort_tiny$S.o"
         $CC $OPT $NF $W $TINY $INC probes-v/vab.c sort.c "$d/e1base/sort_tiny$S.o" $PAR -o "$d/vab_e1_tiny$S" ;;
    # shellcheck disable=SC2086
    vab_e1_tsan) F="-O1 -g -fsanitize=thread"
         $CC $F $W $TINY $INC $REN -c "$d/e1base/sort.c" -o "$d/e1base/sort_tsan$S.o"
         $CC $F $NF $W $TINY $INC probes-v/vab.c sort.c "$d/e1base/sort_tsan$S.o" $PAR -o "$d/vab_e1_tsan$S" ;;
    # shellcheck disable=SC2086
    vab_e1_asan) F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
         $CC $F $W $TINY $INC $REN -c "$d/e1base/sort.c" -o "$d/e1base/sort_asan$S.o"
         $CC $F $NF $W $TINY $INC probes-v/vab.c sort.c "$d/e1base/sort_asan$S.o" $PAR -o "$d/vab_e1_asan$S" ;;
    # CLAUDE 2026-12-24 (lane E1): the prefilter ring's test (probes-e1/ringtest.c), plain and under ThreadSanitizer
    ringtest) $CC $OPT $W -Wno-unused-function $INC probes-e1/ringtest.c -lpthread -o "$d/ringtest$S" ;;
    ringtest_tsan) $CC -O1 -g -fsanitize=thread $W -Wno-unused-function $INC probes-e1/ringtest.c -lpthread -o "$d/ringtest_tsan$S" ;;
  esac
done
