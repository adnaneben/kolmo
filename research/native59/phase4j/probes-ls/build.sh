#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Builds lane LS's step-0 probes (plan/ROUND10.md lane LS) into
# build/p4j/ls/ of this worktree. Nothing here edits a codec file: the probe copies are made from git objects.
#   tree        scratch trees of the base (claude/p4j-r9 895f715b) and of p4j-r7c (ef762266) under $LS_T (default
#               build/p4j/ls/t), with lsframe.py's LS_BLK probe in a copy of the base's frame.c (tree r9p)
#   prof_r7c    probes-tf/mk.sh's bench command line + -DP4J_PROF on p4j-r7c's tree (TF's profiler build: method check)
#   prof_r9     the same on the base tree with the LS_BLK probe (-DP4J_PROF -DLS_BLK): stage table + block lengths
#   off         the r9p tree with no switch, as build.sh cli names it (p4j-r9): its __text must equal bench/bin/p4j-r9's
#   stage0      stage_ls.c on the base sort.c (stage_ls0) and a byte copy (stage_ls0aa, the A/A arm)
#   stagep NAME "FLAGS"   stage_ls.c on lspatch.py's probe copy of the base sort.c with FLAGS (e.g. -DH_DIST=128)
#   stagex      IK's exact free-cursor ceiling (probes-ik/ceil_exact.py, claude/p4j-ik) on the base sort.c, every
#               integer level (IL_AMAX=0) -> stage_lsx; and its comparator, the base with IL_AMAX=0 -> stage_ls0na
#   vabls NAME "FLAGS"    vab_ls.c: the probe copy with FLAGS against the base sorter (renamed v0_*)
#   offp        lspatch.py's copy with no switch: stage_ls text must equal stage_ls0's
# Development hints only, not timing.
set -eu
cd "$(dirname "$0")/.."
here=$(pwd -P)
root=$(cd ../../.. && pwd -P)
d=$root/build/p4j/ls
T=${LS_T:-$d/t}
mkdir -p "$d/base" "$T"
CC=${CC:-cc}
OPT="-O3 -mcpu=native -ffp-contract=off"
W="-std=c11 -Wall -Wextra -Werror"
INC="-I$here -I$root/src"
PAR="$root/src/algo/par.c -lpthread"
PW="-std=c11 -Wall -Wextra -DP4J_SORT_PROBE"
BASE=895f715b
git -C "$here" show "$BASE:research/native59/phase4j/sort.c" > "$d/base/sort.c"
python3 -I probes-ls/lspatch.py "$d/base/sort.c" "$d/base/sort_ls.c"
REN="-Db4_sa=v0_b4_sa -Db4_forward=v0_b4_forward -Db4_forward_col=v0_b4_forward_col -Db4_sort_par_heap=v0_b4_sort_par_heap -Db4_forward_col_counted=v0_b4_forward_col_counted"
t=$1; shift
case $t in
  tree)
    for p in r9:$BASE r7c:ef762266; do
      nm=${p%%:*}; rv=${p#*:}
      rm -rf "$T/$nm"; mkdir -p "$T/$nm"
      git -C "$root" archive "$rv" research/native59/phase4j | tar -x -C "$T/$nm"
      ln -s "$root/src" "$T/$nm/src"
    done
    rm -rf "$T/r9p"; cp -R "$T/r9" "$T/r9p"; rm "$T/r9p/src"; ln -s "$root/src" "$T/r9p/src"
    python3 -I probes-ls/lsframe.py "$T/r9/research/native59/phase4j/frame.c" "$T/r9p/research/native59/phase4j/frame.c" ;;
  prof_r7c) sh probes-ls/mk.sh "$T/r7c/research/native59/phase4j" "$d/prof-r7c" -DP4J_PROF ;;
  prof_r9) sh probes-ls/mk.sh "$T/r9p/research/native59/phase4j" "$d/prof-r9" -DP4J_PROF -DLS_BLK ;;
  off) mkdir -p "$d/off"; sh probes-ls/mk.sh "$T/r9p/research/native59/phase4j" "$d/off/p4j-r9"
       otool -t "$d/off/p4j-r9" | tail -n +2 > "$d/off/a.txt"
       otool -t /Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/p4j-r9 | tail -n +2 > "$d/off/b.txt"
       if cmp -s "$d/off/a.txt" "$d/off/b.txt"; then echo "OFF TEXT IDENTICAL (r9p tree without LS_BLK vs bench/bin/p4j-r9)"; else echo "OFF TEXT DIFFERS"; exit 1; fi ;;
  # shellcheck disable=SC2086
  stage0) $CC $OPT $PW $INC probes-ls/stage_ls.c "$d/base/sort.c" $PAR -o "$d/stage_ls0"; cp "$d/stage_ls0" "$d/stage_ls0aa" ;;
  # shellcheck disable=SC2086
  stagep) nm=$1; fl=${2:-}; $CC $OPT $PW $fl $INC probes-ls/stage_ls.c "$d/base/sort_ls.c" $PAR -o "$d/stage_$nm" ;;
  stagex) git -C "$here" show claude/p4j-ik:research/native59/phase4j/probes-ik/ceil_exact.py > "$d/base/ceil_exact.py"
          python3 -I "$d/base/ceil_exact.py" "$d/base/sort.c" "$d/base/sort_exact.c"
          # shellcheck disable=SC2086
          $CC $OPT $PW -Wno-unused-function -DIL_AMAX=0 $INC probes-ls/stage_ls.c "$d/base/sort_exact.c" $PAR -o "$d/stage_lsx"
          # shellcheck disable=SC2086
          $CC $OPT $PW -DIL_AMAX=0 $INC probes-ls/stage_ls.c "$d/base/sort.c" $PAR -o "$d/stage_ls0na" ;;
  # shellcheck disable=SC2086
  vabls) nm=$1; fl=${2:-}
         $CC $OPT $W $INC $REN -c "$d/base/sort.c" -o "$d/base/sort_v0.o"
         $CC $OPT $W $fl $INC probes-ls/vab_ls.c "$d/base/sort_ls.c" "$d/base/sort_v0.o" $PAR -o "$d/vabls_$nm" ;;
  # shellcheck disable=SC2086
  offp) $CC $OPT $PW $INC probes-ls/stage_ls.c "$d/base/sort_ls.c" $PAR -o "$d/stage_lsoff"
        otool -t "$d/stage_lsoff" | tail -n +2 > "$d/offp-a.txt"; otool -t "$d/stage_ls0" | tail -n +2 > "$d/offp-b.txt"
        if cmp -s "$d/offp-a.txt" "$d/offp-b.txt"; then echo "OFFP TEXT IDENTICAL (lspatch copy without switches vs base)"; else echo "OFFP TEXT DIFFERS"; exit 1; fi ;;
  *) echo "unknown target $t" >&2; exit 1 ;;
esac
