#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane V): new file, not Codex code. Builds lane V's probes into build/p4j/:
#   vab          probes-v/vab.c: this sort.c against the base sorter (sort.c of claude/p4j-sf c7f28c23, extracted by
#                git into build/p4j/vbase/ and linked with its entry points renamed v0_*): `vab check T FILE...`
#                (suffix array, column and rows equal on files, slices and generated hard inputs, at T threads)
#                and `vab time REPS T FILE...` (base and new alternated, 1 and T threads, min of REPS, ns/B)
#   vab_tiny     vab with lane K's tiny windows (-DK_MIN=64 -DK_MINW=16 -DK_WIN=256) in BOTH sorters, so that small
#                generated inputs take lane K's threaded paths (K1) in many windows
#   vab_tsan     vab_tiny under ThreadSanitizer
#   vab_asan     vab_tiny under AddressSanitizer and UndefinedBehaviorSanitizer
#   stage_v      lane H's stage table (probes-v/stage_v.c) on this sort.c; stage_v0 on the base sort.c
# Extra compiler flags in $SA_FLAGS, a name suffix in $SA_SUFFIX, another base commit in $V_BASE.
# Development hints only, not timing.
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j
mkdir -p "$d/vbase"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
OPT="-O3 $NATIVE -ffp-contract=off"
W="-std=c11 -Wall -Wextra -Werror"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
X=${SA_FLAGS:-}
S=${SA_SUFFIX:-}
BASE=${V_BASE:-c7f28c23}
git -C "$here" show "$BASE:research/native59/phase4j/sort.c" > "$d/vbase/sort.c"
REN="-Db4_sa=v0_b4_sa -Db4_forward=v0_b4_forward -Db4_forward_col=v0_b4_forward_col -Db4_sort_par_heap=v0_b4_sort_par_heap"
TINY="-DK_MIN=64 -DK_MINW=16 -DK_WIN=256"
for t in ${*:-vab vab_tiny stage_v stage_v0}; do
  case $t in
    # shellcheck disable=SC2086
    vab) $CC $OPT $X $W $INC $REN -c "$d/vbase/sort.c" -o "$d/vbase/sort$S.o"
         $CC $OPT $X $W $INC probes-v/vab.c sort.c "$d/vbase/sort$S.o" $PAR -o "$d/vab$S" ;;
    # shellcheck disable=SC2086
    vab_tiny) $CC $OPT $X $W $TINY $INC $REN -c "$d/vbase/sort.c" -o "$d/vbase/sort_tiny$S.o"
         $CC $OPT $X $W $TINY $INC probes-v/vab.c sort.c "$d/vbase/sort_tiny$S.o" $PAR -o "$d/vab_tiny$S" ;;
    # shellcheck disable=SC2086
    vab_tsan) F="-O1 -g -fsanitize=thread"
         $CC $F $X $W $TINY $INC $REN -c "$d/vbase/sort.c" -o "$d/vbase/sort_tsan$S.o"
         $CC $F $X $W $TINY $INC probes-v/vab.c sort.c "$d/vbase/sort_tsan$S.o" $PAR -o "$d/vab_tsan$S" ;;
    # shellcheck disable=SC2086
    vab_asan) F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
         $CC $F $X $W $TINY $INC $REN -c "$d/vbase/sort.c" -o "$d/vbase/sort_asan$S.o"
         $CC $F $X $W $TINY $INC probes-v/vab.c sort.c "$d/vbase/sort_asan$S.o" $PAR -o "$d/vab_asan$S" ;;
    # shellcheck disable=SC2086
    stage_v) $CC $OPT $X -std=c11 -Wall -Wextra -DP4J_SORT_PROBE $INC probes-v/stage_v.c sort.c $PAR -o "$d/stage_v$S" ;;
    # shellcheck disable=SC2086
    stage_v0) $CC $OPT $X -std=c11 -Wall -Wextra -DP4J_SORT_PROBE $INC probes-v/stage_v.c "$d/vbase/sort.c" $PAR -o "$d/stage_v0$S" ;;
  esac
done
