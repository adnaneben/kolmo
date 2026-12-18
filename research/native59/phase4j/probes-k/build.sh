#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane K): new file, not Codex code. Builds lane K's probes into build/p4j/:
#   sa_par       probes-k/sa_par.c against sort.c (threaded K1) and probes-h/sort_f.c (the p4j-f sorter, renamed)
#   sa_par_tiny  the same with -DK_MIN=64 -DK_MINW=16 -DK_WIN=256: small inputs already take the threaded path, in many blocks
#   sa_par_tsan  sa_par_tiny under ThreadSanitizer
#   stage_k      probes-h/stage_ab.c (lane H's stage table) against this sort.c; since K1 sort.c needs the crew
#                (src/algo/par.c), which lane H's probes-h/build.sh does not link
#   inv_k        probes-k/inv_k.c, the inverse alone (cycles hint per byte, memory), see that file
# Extra compiler flags in $SA_FLAGS, a name suffix in $SA_SUFFIX. Development hints only, not timing (BRIEF rule 4).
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
X=${SA_FLAGS:-}
S=${SA_SUFFIX:-}
for t in ${*:-sa_par sa_par_tiny stage_k}; do
  case $t in
    # shellcheck disable=SC2086
    sa_par) $CC $OPT $X $W $INC probes-k/sa_par.c sort.c probes-h/sort_f_renamed.c $PAR -o "$d/sa_par$S" ;;
    # shellcheck disable=SC2086
    sa_par_tiny) $CC $OPT $X $W -DK_MIN=64 -DK_MINW=16 -DK_WIN=256 $INC probes-k/sa_par.c sort.c probes-h/sort_f_renamed.c $PAR -o "$d/sa_par_tiny$S" ;;
    # shellcheck disable=SC2086
    sa_par_tsan) $CC -O1 -g -fsanitize=thread $X $W -DK_MIN=64 -DK_MINW=16 -DK_WIN=256 $INC probes-k/sa_par.c sort.c probes-h/sort_f_renamed.c $PAR -o "$d/sa_par_tsan$S" ;;
    # shellcheck disable=SC2086
    stage_k) $CC $OPT $X -std=c11 -Wall -Wextra -DP4J_SORT_PROBE $INC probes-h/stage_ab.c sort.c $PAR -o "$d/stage_k$S" ;;
    # shellcheck disable=SC2086
    inv_k) $CC $OPT $X $W $INC probes-k/inv_k.c sort.c inverse.c $PAR -o "$d/inv_k$S" ;;
  esac
done
