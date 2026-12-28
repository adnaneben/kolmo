#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code. ROUND9.md lane HW's proof "exact decodes of p4j-r8, p4j-r4g and
# p4j-sf frames at 1-16 threads", on the integrated binary: every panel file is coded by each OLD build (one thread,
# policies in $POLICIES, default "10 12": fast, whose decoders HW changed, and auto, which picks fast on some files)
# and the frame is decoded by NEW at every thread count in $THREADS (default "1 2 3 4 8 16"); each result must equal
# the input (cmp). p4j-r8 frames are also covered by panel_cmp (base frames = new frames); p4j-r4g (round 4) and
# p4j-sf (lane SF) write older stream versions that today's decoders still accept.
#   sh olddec.sh NEW TMP PANEL.tsv OLD...     one line per (old, file, policy); "OLDDEC DONE failures=N" at the end
set -u
NEW=$1; TMP=$2; PANEL=$3; shift 3
POLICIES=${POLICIES:-10 12}
THREADS=${THREADS:-1 2 3 4 8 16}
mkdir -p "$TMP"
bad=0; n=0
for old in "$@"; do
  while IFS='	' read -r fam kind bytes path; do
    [ -n "$path" ] || continue
    for p in $POLICIES; do
      if ! KW_POLICY=$p KW_THREADS=1 nice -n 10 "$old" c "$path" "$TMP/f.kw"; then echo "OLD ENCODE FAILED $(basename "$old") p=$p $path"; bad=$((bad+1)); continue; fi
      ok=""
      for t in $THREADS; do
        if KW_THREADS=$t nice -n 10 "$NEW" d "$TMP/f.kw" "$TMP/out" && cmp -s "$TMP/out" "$path"; then ok="$ok $t"
        else echo "DECODE WRONG $(basename "$old") p=$p threads=$t $path"; bad=$((bad+1)); fi
        rm -f "$TMP/out"
      done
      n=$((n+1))
      echo "ok $(basename "$old") p=$p frame=$(wc -c < "$TMP/f.kw" | tr -d ' ') threads:$ok $(basename "$path")"
      rm -f "$TMP/f.kw"
    done
  done < "$PANEL"
done
echo "OLDDEC DONE cases=$n failures=$bad"
[ $bad = 0 ]
