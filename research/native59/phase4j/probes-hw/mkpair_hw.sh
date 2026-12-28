#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only. Lane DC's probes-dc/mkpair.sh (pjlpair: copy A of SRC_A with flags FA, copy
# B of SRC_B with flags FB, bench flags -O3 -mcpu=native -ffp-contract=off) with one change: the external names to
# prefix are not a fixed list but every global symbol the copy defines (nm -g), so that functions added since lane DC
# (lane BF's pjm_enc_tx_counted()) no longer collide.
#   FA="-D..." FB="-D..." sh mkpair_hw.sh OUT SRC_A SRC_B
set -eu
here=$(cd "$(dirname "$0")" && pwd)
model=$here/../model
root=$(cd "$here/../../../.." && pwd)
out=$1; a=$2; b=$3
tmp=$(mktemp -d "${TMPDIR:-/tmp}/hwpair.XXXXXX")
CF="-std=c11 -O3 -mcpu=native -ffp-contract=off -Wall -Wextra -Werror -I$model -I$root/src"
eval nice -n 10 cc $CF ${FA:-} -c "$a" -o "$tmp/probe.o"
: > "$tmp/syms"
nm -gU "$tmp/probe.o" | awk '{print $3}' | sed 's/^_//' >> "$tmp/syms"
for p in A B; do
  : > "$tmp/rename_$p.h"
  sort -u "$tmp/syms" | while read -r s; do echo "#define $s ${p}_$s" >> "$tmp/rename_$p.h"; done
done
eval nice -n 10 cc $CF -include "$tmp/rename_A.h" ${FA:-} -c "$a" -o "$tmp/pairA.o"
eval nice -n 10 cc $CF -include "$tmp/rename_B.h" ${FB:-} -c "$b" -o "$tmp/pairB.o"
nice -n 10 cc -std=c11 -O2 -I"$model" "$here/../probes-dc/pjlpair.c" "$tmp/pairA.o" "$tmp/pairB.o" "$root/src/algo/par.c" -I"$root/src" -lpthread -o "$out"
rm -rf "$tmp"
