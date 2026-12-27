#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# mkpair.sh: build probes-dc/pjlpair.c with copy A of SRC_A (flags FA) and copy B of SRC_B (flags FB), the bench flags
# (-O3 -mcpu=native -ffp-contract=off). After lane DR's probes-dr/mkpair.sh; paths relative to this folder.
# WHO: Claude, 2026-12-26, lane DC (round 8). New file.
#   FA="-D..." FB="-D..." sh mkpair.sh OUT SRC_A SRC_B
set -eu
here=$(cd "$(dirname "$0")" && pwd)
model=$here/../model
root=$(cd "$here/../../../.." && pwd)
out=$1; a=$2; b=$3
tmp=$(mktemp -d "${TMPDIR:-/tmp}/dcpair.XXXXXX")
for p in A B; do
  : > "$tmp/rename_$p.h"
  # CLAUDE 2026-12-27 (lane R9): pjm_enc_tx_counted added (lane BF's extern, round 8): without it two copies of a
  # pjm.c from claude/p4j-r8 on both define it and the link fails (deep.sh on the R8 base tree, R9's proofs).
  for s in pjm_bound pjm_dec pjm_dec_links pjm_dec_t pjm_enc pjm_enc_ex pjm_enc_preset pjm_enc_t pjm_enc_tx pjm_enc_tx_counted pjm_enc_ws pjm_segments pjm_state_bytes; do
    echo "#define $s ${p}_$s" >> "$tmp/rename_$p.h"
  done
done
CF="-std=c11 -O3 -mcpu=native -ffp-contract=off -Wall -Wextra -Werror -I$model -I$root/src"
eval nice -n 10 cc $CF -include "$tmp/rename_A.h" ${FA:-} -c "$a" -o "$tmp/pairA.o"
eval nice -n 10 cc $CF -include "$tmp/rename_B.h" ${FB:-} -c "$b" -o "$tmp/pairB.o"
nice -n 10 cc -std=c11 -O2 -I"$model" "$here/pjlpair.c" "$tmp/pairA.o" "$tmp/pairB.o" "$root/src/algo/par.c" -I"$root/src" -lpthread -o "$out"
rm -rf "$tmp"
