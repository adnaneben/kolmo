#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane BF): new file, not Codex code. Builds lane BF's probes into build/p4j/bf/:
#   stage_base   the stage table (stage_bf.c without BF_STAGE_COUNT) on the BASE sort.c (claude/p4j-r7c, or $BF_BASE)
#   stage_nc     the same on this worktree's sort.c, uncounted entry (b4_forward_col(): must equal the base)
#   stage_bf     this worktree's sort.c through b4_forward_col_counted() (-DBF_STAGE_COUNT): the counting sweep
#   stage_bfW    the same with BF_WAYS=W tables (W in $BF_WAYS_LIST, e.g. "1 2")
#   bfcyc        model stage alone: base pjm_enc_tx() vs pjm_enc_tx_counted() with counts given (bfcyc.c)
#   bfcyc-chk    the same with -DBF_CHECK (depths_from_counts() checked against choose_depths() per segment)
#   vab_bf, vab_bf_san, vab_bf_tsan   vab_bf.c (column, rows and counts of b4_forward_col_counted() against the base
#                sorter, generated inputs with every K, then files) at -O3 native / under ASan+UBSan / under TSan
#   cli-chk      p4j-bf-chk: the command line with -DBF_CHECK (bfcheck.sh runs it over the panel)
#   cli-san, cli-tsan   p4j-bf-cli-san / p4j-bf-cli-tsan: the same under ASan+UBSan / TSan
#   sortcyc      sortcyc.c: cycles of the base sort, this sort uncounted and counted, alternated in one process; checks the
#                column, rows and counts (BF_SUF=x and target sortcycx: the same under another name, e.g. with SA_FLAGS)
# Flags of the bench binaries (-O3 -mcpu=native -ffp-contract=off). Extra flags in $SA_FLAGS. Development only.
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j/bf
mkdir -p "$d/base"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
OPT="-O3 $NATIVE -ffp-contract=off"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
X=${SA_FLAGS:-}
BASE=${BF_BASE:-claude/p4j-r7c}
BF_SUF=${BF_SUF:-}
git -C "$here" show "$BASE:research/native59/phase4j/sort.c" > "$d/base/sort.c"
PW="-std=c11 -Wall -Wextra -Werror -DP4J_SORT_PROBE"
for t in ${*:-stage_base stage_nc stage_bf bfcyc bfcyc-chk}; do
  case $t in
    # shellcheck disable=SC2086
    stage_base) $CC $OPT $X $PW $INC probes-bf/stage_bf.c "$d/base/sort.c" $PAR -o "$d/stage_base" ;;
    # shellcheck disable=SC2086
    stage_nc) $CC $OPT $X $PW $INC probes-bf/stage_bf.c sort.c $PAR -o "$d/stage_nc" ;;
    # shellcheck disable=SC2086
    stage_bf) $CC $OPT $X $PW -DBF_STAGE_COUNT $INC probes-bf/stage_bf.c sort.c $PAR -o "$d/stage_bf" ;;
    stage_ways) for w in ${BF_WAYS_LIST:-1 2}; do
        # shellcheck disable=SC2086
        $CC $OPT $X $PW -DBF_STAGE_COUNT -DBF_WAYS=$w $INC probes-bf/stage_bf.c sort.c $PAR -o "$d/stage_bf$w"; done ;;
    # shellcheck disable=SC2086
    bfcyc) $CC -std=c11 $OPT $X -Wall -Wextra -Werror -I"$here/model" -I"$root/src" probes-bf/bfcyc.c model/pjm.c $PAR -o "$d/bfcyc" ;;
    # shellcheck disable=SC2086
    bfcyc-chk) $CC -std=c11 $OPT $X -Wall -Wextra -Werror -DBF_CHECK -I"$here/model" -I"$root/src" probes-bf/bfcyc.c model/pjm.c $PAR -o "$d/bfcyc-chk" ;;
    sortcyc|sortcyc$BF_SUF)
        # shellcheck disable=SC2086
        $CC -std=c11 $OPT $X -Wall -Wextra -Werror -c -Db4_sa=v0_b4_sa -Db4_forward=v0_b4_forward -Db4_forward_col=v0_b4_forward_col \
            -Db4_sort_par_heap=v0_b4_sort_par_heap $INC "$d/base/sort.c" -o "$d/base/sort-v0.o"
        # shellcheck disable=SC2086
        $CC -std=c11 $OPT $X -Wall -Wextra -Werror $INC probes-bf/sortcyc.c sort.c "$d/base/sort-v0.o" $PAR -o "$d/$t" ;;
    cli-chk)
        # the bench command line with -DBF_CHECK: pjm.c checks every counted segment (counts, depths, heads, runs,
        # shaped) against choose_depths() on the column and aborts on a difference; one stderr line per checked segment
        W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
        # shellcheck disable=SC2086
        $CC $OPT $X -std=c11 -Wall -Wextra -Werror -DBF_CHECK -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" $INC cli.c frame.c sort.c \
            inverse.c model/pjm.c "$root/src/algo/krans.c" $PAR -o "$d/p4j-bf-chk" ;;
    cli-san|cli-tsan)
        # the BF_CHECK command line under ASan+UBSan / TSan (sancli.sh runs them at 1 and 4 threads)
        W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
        case $t in cli-san) F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all";;
                   cli-tsan) F="-O1 -g -fsanitize=thread";; esac
        # shellcheck disable=SC2086
        $CC $F $X -std=c11 -Wall -Wextra -Werror -DBF_CHECK -DP4J_CLI_POLICY=B4_PJM_MIX -I"$W" $INC cli.c frame.c sort.c \
            inverse.c model/pjm.c "$root/src/algo/krans.c" $PAR -o "$d/p4j-bf-$t" ;;
    vab_bf|vab_bf_san|vab_bf_tsan)
        case $t in vab_bf) F="$OPT";; vab_bf_san) F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all";;
                   vab_bf_tsan) F="-O1 -g -fsanitize=thread";; esac
        # shellcheck disable=SC2086
        $CC -std=c11 $F $X -Wall -Wextra -Werror -c -Db4_sa=v0_b4_sa -Db4_forward=v0_b4_forward -Db4_forward_col=v0_b4_forward_col \
            -Db4_sort_par_heap=v0_b4_sort_par_heap $INC "$d/base/sort.c" -o "$d/base/sort-$t.o"
        # shellcheck disable=SC2086
        $CC -std=c11 $F $X -Wall -Wextra -Werror $INC probes-bf/vab_bf.c sort.c "$d/base/sort-$t.o" $PAR -o "$d/$t" ;;
    *) echo "unknown target $t"; exit 2 ;;
  esac
  echo "built $d/$t"
done
