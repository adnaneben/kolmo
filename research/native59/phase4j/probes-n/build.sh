#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane N): new file, not Codex code. Builds lane N's checks into build/p4j/:
#   ls_check          probes-n/ls_check.c against this sort.c and probes-h/sort_f.c (the p4j-f sorter, renamed)
#   ls_check_all      the same with -DN_LS_PERMILLE=0: prefix doubling (N1) at every level where it fits
#   ls_check_abort    with -DN_LS_PERMILLE=0 -DN_LS_BUDGET=1: doubling gives up almost always (SA-IS fallback)
#   ls_check_big      with -DN_LS_PERMILLE=0 -DN_BUF=2: every group of three or more uses the free-region buffer
#   ls_check_stc      with -DN_LS_PERMILLE=0 -DN_LS_ST_CALLOC=1: the bucket array allocated, not in the free region
#   ls_check_tiny     with lane K's tiny windows (-DK_MIN=64 -DK_MINW=16 -DK_WIN=256) and -DN_LS_PERMILLE=0
#   ls_check_tsan     ls_check_tiny under ThreadSanitizer
#   ls_check_asan     ls_check_all under AddressSanitizer and UndefinedBehaviorSanitizer
# Run each as  build/p4j/NAME THREADS [FILE...]. Development checks, not timing (BRIEF rule 4).
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j
mkdir -p "$d"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
OPT="-O3 $NATIVE -ffp-contract=off"
W="-std=c11 -Wall -Wextra -Werror"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
SRC="probes-n/ls_check.c sort.c probes-h/sort_f_renamed.c"
ALL="-DN_LS_PERMILLE=0"
TINY="-DK_MIN=64 -DK_MINW=16 -DK_WIN=256"
for t in ${*:-ls_check ls_check_all ls_check_abort ls_check_big ls_check_stc ls_check_tiny}; do
  case $t in
    # shellcheck disable=SC2086
    ls_check) $CC $OPT $W $INC $SRC $PAR -o "$d/ls_check" ;;
    # shellcheck disable=SC2086
    ls_check_all) $CC $OPT $W $ALL $INC $SRC $PAR -o "$d/ls_check_all" ;;
    # shellcheck disable=SC2086
    ls_check_abort) $CC $OPT $W $ALL -DN_LS_BUDGET=1 $INC $SRC $PAR -o "$d/ls_check_abort" ;;
    # shellcheck disable=SC2086
    ls_check_big) $CC $OPT $W $ALL -DN_BUF=2 $INC $SRC $PAR -o "$d/ls_check_big" ;;
    ls_check_stc) $CC $OPT $W $ALL -DN_LS_ST_CALLOC=1 $INC $SRC $PAR -o "$d/ls_check_stc" ;;
    # shellcheck disable=SC2086
    ls_check_tiny) $CC $OPT $W $ALL $TINY $INC $SRC $PAR -o "$d/ls_check_tiny" ;;
    # shellcheck disable=SC2086
    ls_check_tsan) $CC -O1 -g -fsanitize=thread $W $ALL $TINY $INC $SRC $PAR -o "$d/ls_check_tsan" ;;
    # shellcheck disable=SC2086
    ls_check_asan) $CC -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all $W $ALL -DN_BUF=2 $INC $SRC $PAR -o "$d/ls_check_asan" ;;
  esac
done
