#!/bin/sh
# Sizes only (no timing), one thread per tool: the font corpus (make_corpus.py) under Kolmo main, this build, and the
# leaders installed in /opt/homebrew/bin. Every Kolmo output of this build is decoded and compared with the input.
#
# usage: run.sh CORPUS_DIR SPLIT KOLMO_MAIN KOLMO_BUILD OUT.tsv [paq]
#   SPLIT: dev or holdout. With "paq", paq8px -8 runs on the subset (every 6th file of at most 1 MiB, by name).
# Columns: file bytes brotli11 xz9e main3 main5 main9 mainU build3 build5 build9 buildU [woff2] paq8 (- when not run)
set -eu
# The font route is opt-in (KOLMO_T_REBUILD, which the CLI sets from KOLMO_REBUILD=1); main has no such switch and
# ignores the variable.
export KOLMO_REBUILD=1
C=$1/$2; MAIN=$3; NEW=$4; OUT=$5; PAQ=${6:-}
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
W2=$(command -v woff2_compress || true)
printf 'file\tbytes\tbrotli11\txz9e\tmain3\tmain5\tmain9\tmainU\tbuild3\tbuild5\tbuild9\tbuildU\twoff2\tpaq8\n' > "$OUT"
i=0
for f in "$C"/*; do
  i=$((i + 1)); b=$(basename "$f"); n=$(wc -c < "$f" | tr -d ' ')
  row="$b	$n	$(nice -n 15 brotli -q 11 -c "$f" | wc -c | tr -d ' ')	$(nice -n 15 xz -9e -T1 -c "$f" | wc -c | tr -d ' ')"
  for L in 3 5 9 U; do row="$row	$(nice -n 15 "$MAIN" -$L -T1 -c "$f" | wc -c | tr -d ' ')"; done
  for L in 3 5 9 U; do
    nice -n 15 "$NEW" -$L -T1 -c "$f" > "$T/o"
    "$NEW" -d -c "$T/o" | cmp -s - "$f" || { echo "ROUND TRIP FAILED: $f -$L" >&2; exit 1; }
    row="$row	$(wc -c < "$T/o" | tr -d ' ')"
  done
  w=-; if [ -n "$W2" ]; then cp "$f" "$T/x.ttf"; "$W2" "$T/x.ttf" >/dev/null 2>&1 && w=$(wc -c < "$T/x.woff2" | tr -d ' '); fi
  p=-
  if [ "$PAQ" = paq ] && [ $((i % 6)) -eq 0 ] && [ "$n" -le 1048576 ]; then
    cp "$f" "$T/p"; (cd "$T" && nice -n 15 paq8px -8 p p.paq8px >/dev/null 2>&1) && p=$(wc -c < "$T/p.paq8px" | tr -d ' '); rm -f "$T/p" "$T/p.paq8px"
  fi
  printf '%s\t%s\t%s\n' "$row" "$w" "$p" >> "$OUT"
done
