#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-17 (lane H): new file, not Codex code. Builds lane H's probes into build/p4j/:
#   stage_probe   the encoder with the sort's stage probe (-DP4J_SORT_PROBE), see stage_probe.c (SP_REPS=k: k encodes,
#                 for a sampling profiler: `sample PID` shows the split between sort, run coder and mode trial)
#   stage_ab      one 32 MiB block sort, per recursion level and stage, minimum over repetitions (stage_ab.c)
#   sort_bench    back-to-back A/B of b4_forward_col(): this sort.c against probes-h/sort_f.c (sort_bench.c)
#   inv_bench     b4_inverse() cost per byte against the number of sampled rows (inv_bench.c; not in the default)
#   sa_cmp        the suffix array of sort.c against probes-h/sort_f.c (sort.c as of claude/p4j-f 64a28fa7,
#                 entry points renamed f_*) on files, slices and generated inputs: see sa_cmp.c
# Extra compiler flags (for example -DH_DIST=32 to try another look-ahead) go in $SA_FLAGS, a name suffix in
# $SA_SUFFIX. Development hints only, not timing (BRIEF rule 4).
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j
mkdir -p "$d"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
OPT="-O3 $NATIVE -ffp-contract=off"
J="$here/frame.c $here/sort.c $here/inverse.c $here/model/pjm.c"
LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
X=${SA_FLAGS:-}
S=${SA_SUFFIX:-}
for t in ${*:-stage_probe stage_ab sort_bench sa_cmp}; do
  case $t in
    # shellcheck disable=SC2086
    stage_probe) $CC $OPT $X -std=c11 -Wall -Wextra -DP4J_SORT_PROBE -I"$here" -I"$root/src" probes-h/stage_probe.c $J $LIBS -o "$d/stage_probe$S" ;;
    # shellcheck disable=SC2086
    # CLAUDE 2026-12-18 (lane R3): stage_ab and sort_bench now link src/algo/par.c with -I src: sort.c needs it since
    # lane K (threaded sort, K1); lane K reported that these two targets no longer linked.
    stage_ab) $CC $OPT $X -std=c11 -Wall -Wextra -DP4J_SORT_PROBE -I"$here" -I"$root/src" probes-h/stage_ab.c sort.c "$root/src/algo/par.c" -lpthread -o "$d/stage_ab$S" ;;
    # shellcheck disable=SC2086
    sort_bench) $CC $OPT $X -std=c11 -Wall -Wextra -I"$here" -I"$root/src" probes-h/sort_bench.c sort.c probes-h/sort_f_renamed.c "$root/src/algo/par.c" -lpthread -o "$d/sort_bench$S" ;;
    # shellcheck disable=SC2086
    inv_bench) $CC $OPT $X -std=c11 -Wall -Wextra -I"$here" -I"$root/src" probes-h/inv_bench.c sort.c inverse.c "$root/src/algo/par.c" -lpthread -o "$d/inv_bench$S" ;;
    # shellcheck disable=SC2086
    sa_cmp) $CC $OPT $X -std=c11 -Wall -Wextra -I"$here" -I"$root/src" probes-h/sa_cmp.c sort.c probes-h/sort_f_renamed.c -o "$d/sa_cmp$S" ;;
  esac
done
