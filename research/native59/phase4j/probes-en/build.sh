#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane EN): new file, not Codex code. Builds lane EN's probes into build/p4j/en/:
#   stage_en0    lane V's stage table (probes-v/stage_v.c) on the BASE sort.c (claude/p4j-r6fix b56dd3a4 or $EN_BASE)
#   stage_ennt   the same on a CEILING copy of the base sort.c whose one-thread byte-level naming does not read the
#                text (newclass() replaced by the length test only, the text prefetch dropped): its names are WRONG,
#                it is for timing the naming stage only (ROUND7.md lane EN step 0: "V2's timing build sets the
#                ceiling"; lane V built the same thing and did not keep it, lanes/V.md section 3)
#   stage_ennl   a second ceiling copy: no text read AND no sublen() (the naming loop writes names only): the most
#                the fused naming could save inside the naming stage (names wrong as well)
#   stage_en     the stage table on this worktree's sort.c (the fused naming)
#   vab          lane V's same-output check / A/B timer (probes-v/vab.c) of this sort.c against the base sorter
#   vab_tiny, vab_tsan, vab_asan   as probes-v/build.sh, against the base sorter
# Extra compiler flags in $SA_FLAGS. Development hints only, not timing.
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j/en
mkdir -p "$d/base"
CC=${CC:-cc}
case "$(uname -s)-$(uname -m)" in Darwin-arm64) NATIVE="-mcpu=native" ;; *) NATIVE="-march=native" ;; esac
OPT="-O3 $NATIVE -ffp-contract=off"
W="-std=c11 -Wall -Wextra -Werror"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
X=${SA_FLAGS:-}
BASE=${EN_BASE:-b56dd3a4}
git -C "$here" show "$BASE:research/native59/phase4j/sort.c" > "$d/base/sort.c"
# the ceiling copies: the lines of the one-thread naming loop, matched exactly (the build stops if they moved)
python3 -I - "$d/base/sort.c" <<'PYEOF'
import sys
src = open(sys.argv[1]).read()
nt = [("if(j+H_PFN<m) { int z=order[j+H_PFN]; pf_sym(&s,z,wide); prefetch_w(order,m+z/2); }",
       "if(j+H_PFN<m) { int z=order[j+H_PFN]; if(wide) pf_sym(&s,z,wide); prefetch_w(order,m+z/2); }"),
      ("int nc=!j || newclass(&s,prev,prevlen,y,len,wide);",
       "int nc=!j || (wide?newclass(&s,prev,prevlen,y,len,wide):!(len && len==prevlen));")]
nl = [("int y=order[j],len=sublen(&s,y,words);", "int y=order[j],len=wide?sublen(&s,y,words):1;")]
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
for t in ${*:-stage_en0 stage_ennt stage_ennl stage_en vab}; do
  case $t in
    # shellcheck disable=SC2086
    stage_en0) $CC $OPT $X $PW $INC probes-v/stage_v.c "$d/base/sort.c" $PAR -o "$d/stage_en0" ;;
    # shellcheck disable=SC2086
    stage_ennt) $CC $OPT $X $PW -Wno-unused-function $INC probes-v/stage_v.c "$d/base/sort_nt.c" $PAR -o "$d/stage_ennt" ;;
    # shellcheck disable=SC2086
    stage_ennl) $CC $OPT $X $PW -Wno-unused-function $INC probes-v/stage_v.c "$d/base/sort_nl.c" $PAR -o "$d/stage_ennl" ;;
    # shellcheck disable=SC2086
    stage_en) $CC $OPT $X $PW $INC probes-v/stage_v.c sort.c $PAR -o "$d/stage_en" ;;
    # shellcheck disable=SC2086
    vab) $CC $OPT $X $W $INC $REN -c "$d/base/sort.c" -o "$d/base/sort.o"
         $CC $OPT $X $W $INC probes-v/vab.c sort.c "$d/base/sort.o" $PAR -o "$d/vab" ;;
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
  esac
done
