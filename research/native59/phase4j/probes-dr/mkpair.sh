#!/bin/sh
# CLAUDE 2026-12-25 (lane DR): build pjpair with copy A of SRC_A (flags FA) and copy B of SRC_B (flags FB).
#   FA="..." FB="..." mkpair.sh OUT SRC_A SRC_B
set -eu
S=/private/tmp/claude-501/s/022577916842/scratchpad/dr
W=/Users/adnanbenali/Projects/kolmo/.claude/worktrees/wf_4d2a5633-09b-3
M=$W/research/native59/phase4j/model
out=$1; a=$2; b=$3
for p in A B; do
  : > $S/rename_$p.h
  for s in pjm_bound pjm_dec pjm_dec_links pjm_dec_t pjm_enc pjm_enc_ex pjm_enc_preset pjm_enc_t pjm_enc_tx pjm_enc_ws pjm_segments pjm_state_bytes; do
    echo "#define $s ${p}_$s" >> $S/rename_$p.h
  done
done
CF="-std=c11 -O3 -mcpu=native -ffp-contract=off -Wall -Wextra -I$M -I$W/src"
eval nice -n 10 cc $CF -include $S/rename_A.h ${FA:-} -c $a -o $S/pairA.o
eval nice -n 10 cc $CF -include $S/rename_B.h ${FB:-} -c $b -o $S/pairB.o
nice -n 10 cc -std=c11 -O2 $S/pjpair.c $S/pairA.o $S/pairB.o $W/src/algo/par.c -I$W/src -lpthread -o $out
