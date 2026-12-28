#!/bin/sh
# CLAUDE 2026-12-25 (lane DR): decision counts per block-sorted string (pjdrive-stats -b), lite / mix / fast
S=/private/tmp/claude-501/s/022577916842/scratchpad
mkdir -p $S/dr/stats
for p in lite mix fast; do
  for f in $S/bwt/*.b[0-9]*; do
    n=$(basename $f)
    [ -s $S/dr/stats/$n.$p.stats ] || nice -n 10 $S/dr/bin/pjdrive-stats -p $p -b $f > /dev/null 2> $S/dr/stats/$n.$p.stats
  done
done
echo STATS DONE
