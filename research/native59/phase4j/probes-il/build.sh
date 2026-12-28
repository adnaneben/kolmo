#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane IL): new file, not Codex code. Builds lane IL's probes into build/p4j/il/ (plan/ROUND8.md
# lane IL; lanes/IL.md):
#   stage_il0    lane V's stage table (probes-v/stage_v.c) on the BASE sort.c (claude/p4j-r7c ef762266, or $IL_BASE)
#   stage_il0aa  a byte copy of stage_il0 (the A/A arm)
#   stage_ilnt   CEILING copy of the base: the integer levels' naming loop does not read the names (newclass() replaced
#                by the length test, the names' prefetch dropped): its names are WRONG; for timing the L1+ naming only
#   stage_ilnl   CEILING copy: no name read AND no sublen() in the integer naming loop (it writes names only, every
#                boundary a new class): the most a naming fused into the integer levels' first induction could save
#                inside the naming stage (names wrong, and the levels below it are skipped: read only its L1 naming)
#   stage_il     the stage table on this worktree's sort.c
#   vab          lane V's same-output check / A/B timer (probes-v/vab.c) of this sort.c against the base sorter
#   vab_ilc      vab with -DIL_CHECK (every recomputed value against the old computation, abort on a difference)
#   vab_tiny, vab_tsan, vab_asan   as probes-en/build.sh, against the base sorter (K_MIN 64, K_MINW 16, K_WIN 256)
# Extra compiler flags in $SA_FLAGS. Development hints only, not timing.
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j/il
mkdir -p "$d/base"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
OPT="-O3 $NATIVE -ffp-contract=off"
W="-std=c11 -Wall -Wextra -Werror"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
X=${SA_FLAGS:-}
BASE=${IL_BASE:-ef762266}
git -C "$here" show "$BASE:research/native59/phase4j/sort.c" > "$d/base/sort.c"
# the ceiling copies: lines of the integer levels' naming loop (the `else` branch after lane EN's byte-level loop),
# matched exactly (the build stops if they moved)
python3 -I - "$d/base/sort.c" <<'PYEOF'
import sys
src = open(sys.argv[1]).read()
nt = [("if(j+H_PFN<m) { int z=order[j+H_PFN]; pf_sym(&s,z,wide); prefetch_w(order,m+z/2); }",
       "if(j+H_PFN<m) { int z=order[j+H_PFN]; prefetch_w(order,m+z/2); }"),
      ("int nc=!j || newclass(&s,prev,prevlen,y,len,wide);",
       "int nc=!j || !(len && len==prevlen); (void)prev;")]
nl = [("int y=order[j],len=sublen(&s,y,words);", "int y=order[j],len=0;")]
def sub(t, pairs):
    for a, b in pairs:
        if t.count(a) != 1: sys.exit("ceiling patch did not apply: " + a)
        t = t.replace(a, b)
    return t
t = sub(src, nt); open(sys.argv[1][:-2] + "_nt.c", "w").write(t)
open(sys.argv[1][:-2] + "_nl.c", "w").write(sub(t, nl))
PYEOF
REN="-Db4_sa=v0_b4_sa -Db4_forward=v0_b4_forward -Db4_forward_col=v0_b4_forward_col -Db4_sort_par_heap=v0_b4_sort_par_heap"
TINY="-DK_MIN=64 -DK_MINW=16 -DK_WIN=256"
PW="-std=c11 -Wall -Wextra -DP4J_SORT_PROBE"
for t in ${*:-stage_il0 stage_ilnt stage_ilnl stage_il vab}; do
  case $t in
    # shellcheck disable=SC2086
    stage_il0) $CC $OPT $X $PW $INC probes-v/stage_v.c "$d/base/sort.c" $PAR -o "$d/stage_il0"
               cp "$d/stage_il0" "$d/stage_il0aa" ;;
    # shellcheck disable=SC2086
    stage_ilnt) $CC $OPT $X $PW -Wno-unused-function -Wno-unused-variable $INC probes-v/stage_v.c "$d/base/sort_nt.c" $PAR -o "$d/stage_ilnt" ;;
    # shellcheck disable=SC2086
    stage_ilnl) $CC $OPT $X $PW -Wno-unused-function -Wno-unused-variable $INC probes-v/stage_v.c "$d/base/sort_nl.c" $PAR -o "$d/stage_ilnl" ;;
    # shellcheck disable=SC2086
    stage_il) $CC $OPT $X $PW $INC probes-v/stage_v.c sort.c $PAR -o "$d/stage_il" ;;
    # shellcheck disable=SC2086
    vab) $CC $OPT $X $W $INC $REN -c "$d/base/sort.c" -o "$d/base/sort.o"
         $CC $OPT $X $W $INC probes-v/vab.c sort.c "$d/base/sort.o" $PAR -o "$d/vab" ;;
    # shellcheck disable=SC2086
    vab_ilc) $CC $OPT $X $W $INC $REN -c "$d/base/sort.c" -o "$d/base/sort.o"
         $CC $OPT $X -DIL_CHECK $W $INC probes-v/vab.c sort.c "$d/base/sort.o" $PAR -o "$d/vab_ilc" ;;
    # shellcheck disable=SC2086
    vab_ilc_tiny) $CC $OPT $X $W $TINY $INC $REN -c "$d/base/sort.c" -o "$d/base/sort_tiny.o"
         $CC $OPT $X -DIL_CHECK $W $TINY $INC probes-v/vab.c sort.c "$d/base/sort_tiny.o" $PAR -o "$d/vab_ilc_tiny" ;;
    # shellcheck disable=SC2086
    vab_tiny) $CC $OPT $X $W $TINY $INC $REN -c "$d/base/sort.c" -o "$d/base/sort_tiny.o"
         $CC $OPT $X $W $TINY $INC probes-v/vab.c sort.c "$d/base/sort_tiny.o" $PAR -o "$d/vab_tiny" ;;
    # shellcheck disable=SC2086
    vab_tsan) F="-O1 -g -fsanitize=thread"
         $CC $F $X $W $TINY $INC $REN -c "$d/base/sort.c" -o "$d/base/sort_tsan.o"
         $CC $F $X $W $TINY $INC probes-v/vab.c sort.c "$d/base/sort_tsan.o" $PAR -o "$d/vab_tsan" ;;
    # shellcheck disable=SC2086
    vab_asan) F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
         $CC $F $X $W $TINY $INC $REN -c "$d/base/sort.c" -o "$d/base/sort_asan.o"
         $CC $F $X $W $TINY $INC probes-v/vab.c sort.c "$d/base/sort_asan.o" $PAR -o "$d/vab_asan" ;;
    # shellcheck disable=SC2086
    vab_asan1) F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
         $CC $F $X $W $INC $REN -c "$d/base/sort.c" -o "$d/base/sort_asan1.o"
         $CC $F $X $W $INC probes-v/vab.c sort.c "$d/base/sort_asan1.o" $PAR -o "$d/vab_asan1" ;;
    *) echo "unknown target $t" >&2; exit 1 ;;
  esac
done
