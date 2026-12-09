#!/bin/sh
# Sizes only, one thread: the analysis-planner misfire on font programs (draft PR #126's finding). For each file of a
# corpus split: Kolmo main as is, main with --analysis none, and this build (whose font route codes the layout parts
# without the planner at max and ultra), at -9 and -U.
#
# usage: misfire.sh CORPUS_DIR SPLIT KOLMO_MAIN KOLMO_BUILD OUT.tsv [GLOB]
# Columns: file bytes main9 main9_none build9 mainU mainU_none buildU
set -eu
# The font route is opt-in (KOLMO_T_REBUILD, which the CLI sets from KOLMO_REBUILD=1); main has no such switch and
# ignores the variable.
export KOLMO_REBUILD=1
C=$1/$2; MAIN=$3; NEW=$4; OUT=$5; G=${6:-*}
printf 'file\tbytes\tmain9\tmain9_none\tbuild9\tmainU\tmainU_none\tbuildU\n' > "$OUT"
sz() { nice -n 15 "$@" | wc -c | tr -d ' '; }
for f in "$C"/$G; do
  [ -f "$f" ] || continue
  row="$(basename "$f")	$(wc -c < "$f" | tr -d ' ')"
  for L in 9 U; do
    row="$row	$(sz "$MAIN" -$L -T1 -c "$f")	$(sz "$MAIN" -$L -T1 --analysis none -c "$f")	$(sz "$NEW" -$L -T1 -c "$f")"
  done
  printf '%s\n' "$row" >> "$OUT"
done
