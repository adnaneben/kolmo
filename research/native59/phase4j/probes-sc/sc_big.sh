#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file. Whole .kwb files of lane SC's edge sizes against the base binary:
#   128 MiB - 1, 128 MiB (one kwrap segment, KW_SEG_MAX = B4_MAX), 128 MiB + 1 and 130 MiB (two segments: the shell's
#   running CRC across segments; the second segment of 1 byte and of 2 MiB), 3 MiB of random bytes (the segment is
#   stored: the shell's own chain), a 130 MiB file whose second segment is random (coded + stored), the empty file
#   and a 1-byte file.
# Contents: the panel files concatenated (mixed blocks), cut to length. For each file, policy in $POLICIES (default
# 7-12) and thread count in $THREADS (default "1 4"): BASE c and NEW c must write identical files (cmp), and both
# binaries must decode the file exactly. Generated inputs live in TMP and are deleted at the end.
#   sh sc_big.sh BASE NEW TMP
set -eu
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
BASE=$1; NEW=$2; TMP=$3
POLICIES=${POLICIES:-7 8 9 10 11 12}; THREADS=${THREADS:-1 4}
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running" >&2; exit 3; }
mkdir -p "$TMP"
M=134217728
pool=$TMP/pool
: > "$pool"
while [ "$(wc -c < "$pool")" -lt $((M + 4194304)) ]; do
  awk -F'\t' '{print $4}' "$V/levels-speed-20261216/files.tsv" | while read -r f; do cat "$f"; done >> "$pool"
done
head -c $((M - 1)) "$pool" > "$TMP/m-1"
head -c $M "$pool" > "$TMP/m"
head -c $((M + 1)) "$pool" > "$TMP/m+1"
head -c $((M + 2097152)) "$pool" > "$TMP/m+2m"
head -c 3145728 /dev/urandom > "$TMP/rand3m"
{ head -c $M "$pool"; head -c 2097152 /dev/urandom; } > "$TMP/m+rand2m"
: > "$TMP/empty"
printf 'x' > "$TMP/one"
rm -f "$pool"
n=0
for f in m-1 m m+1 m+2m rand3m m+rand2m empty one; do
  for p in $POLICIES; do
    for t in $THREADS; do
      KW_POLICY=$p KW_THREADS=$t nice -n 10 "$BASE" c "$TMP/$f" "$TMP/b.kwb"
      KW_POLICY=$p KW_THREADS=$t nice -n 10 "$NEW" c "$TMP/$f" "$TMP/n.kwb"
      cmp -s "$TMP/b.kwb" "$TMP/n.kwb" || { echo "DIFFERENT KWB $f policy=$p threads=$t"; exit 1; }
      KW_THREADS=$t nice -n 10 "$BASE" d "$TMP/n.kwb" "$TMP/b.out"
      KW_THREADS=$t nice -n 10 "$NEW" d "$TMP/n.kwb" "$TMP/n.out"
      cmp -s "$TMP/b.out" "$TMP/$f" || { echo "BASE DECODE WRONG $f policy=$p threads=$t"; exit 1; }
      cmp -s "$TMP/n.out" "$TMP/$f" || { echo "NEW DECODE WRONG $f policy=$p threads=$t"; exit 1; }
      echo "same $f policy=$p threads=$t $(wc -c < "$TMP/n.kwb" | tr -d ' ') segwords $(KW_VERBOSE=1 KW_POLICY=$p KW_THREADS=$t "$NEW" c "$TMP/$f" "$TMP/v.kwb" 2>&1 | sed 's/.*segments=\([0-9]*\) coded=\([0-9]*\) stored=\([0-9]*\).*/\1 \2 \3/')"
      rm -f "$TMP/b.kwb" "$TMP/n.kwb" "$TMP/b.out" "$TMP/n.out" "$TMP/v.kwb"
      n=$((n+1))
    done
  done
done
rm -f "$TMP/m-1" "$TMP/m" "$TMP/m+1" "$TMP/m+2m" "$TMP/rand3m" "$TMP/m+rand2m" "$TMP/empty" "$TMP/one"
echo "SCBIG ALL SAME: $n cases (whole .kwb identical, both decoders exact)"
