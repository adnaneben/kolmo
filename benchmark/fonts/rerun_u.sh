#!/bin/sh
# Re-measures the build columns of a run.sh sizes TSV with a new build, one thread: -U is coded, decoded and compared
# with the input; at -3, -5 and -9 (where the route is off since R19b) the build's frame must equal main's byte for byte,
# so those columns are checked against main and copied. The other columns are kept.
#
# usage: rerun_u.sh CORPUS_DIR SPLIT KOLMO_MAIN KOLMO_BUILD IN.tsv OUT.tsv
set -eu
# The font route is opt-in (KOLMO_T_REBUILD, which the CLI sets from KOLMO_REBUILD=1); main has no such switch and
# ignores the variable.
export KOLMO_REBUILD=1
C=$1/$2; MAIN=$3; NEW=$4; IN=$5; OUT=$6
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
head -1 "$IN" > "$OUT"
tail -n +2 "$IN" | while IFS='	' read -r file bytes br xz m3 m5 m9 mU b3 b5 b9 bU w2 pq; do
  f="$C/$file"
  for L in 3 5 9; do
    nice -n 15 "$MAIN" -$L -T1 -c "$f" > "$T/a"; nice -n 15 "$NEW" -$L -T1 -c "$f" > "$T/b"
    cmp -s "$T/a" "$T/b" || { echo "NOT MAIN'S BYTES: $file -$L" >&2; exit 1; }
  done
  nice -n 15 "$NEW" -U -T1 -c "$f" > "$T/o"
  "$NEW" -d -c "$T/o" | cmp -s - "$f" || { echo "ROUND TRIP FAILED: $file -U" >&2; exit 1; }
  u=$(wc -c < "$T/o" | tr -d ' ')
  printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' "$file" "$bytes" "$br" "$xz" "$m3" "$m5" "$m9" "$mU" "$m3" "$m5" "$m9" "$u" "$w2" "$pq" >> "$OUT"
done
