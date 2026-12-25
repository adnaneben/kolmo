#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane RF): new file, not Codex code. Copy of the scratch script that re-measured, three times each,
# alternated, the lite encoder peaks of p4j-sf and p4j-rf on keep cases measured 1.1-2.0 MB above p4j-sf in the loaded
# differential (share100_48M was re-measured the same way by hand). Paths are those of the session's scratch folder.
S=/private/tmp/claude-501/s/022577916842/scratchpad/rf/fk
G=/private/tmp/claude-501/s/022577916842/scratchpad/rf/gen
H=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_a1ac1d35-304-1/research/native59/phase4j
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
one() { # name threads
  for k in 1 2 3; do
    for b in p4j-sf p4j-rf; do
      KW_POLICY=8 KW_THREADS=$2 /usr/bin/time -l $B/$b c $S/x $S/o.z 2> $S/t
      echo "$1 T$2 $b run$k z=$(wc -c < $S/o.z | tr -d ' ') rss=$(grep 'maximum resident' $S/t | awk '{print $1}') instr=$(grep 'instructions retired' $S/t | awk '{print $1}')"
    done
  done
}
python3 -I $G/owngen.py rel_xml_brackets_44M $S/x; one rel_xml_brackets_44M 1
python3 -I $G/owngen.py same_akiyo_mut1pct_48M $S/x; one same_akiyo_mut1pct_48M 1
python3 -I $H/probes-r4f/diffgen.py 344 $S/x > /dev/null; one diffgen:344 1
python3 -I $H/probes-r4f/diffgen.py 353 $S/x > /dev/null; one diffgen:353 4
python3 -I $H/probes-r4f/diffgen.py 357 $S/x > /dev/null; one diffgen:357 1
rm -f $S/x $S/o.z
