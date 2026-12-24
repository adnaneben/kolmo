#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): compile two pjm.c versions to assembly with the bench flags and say which model
# functions differ (each from its label to its .cfi_endproc; labels normalised; .loc lines dropped), with line counts.
#   sh asmcmp.sh OLD_DIR NEW_DIR   (each holds pjm.c and pjm.h)
set -eu
here=$(cd "$(dirname "$0")" && pwd -P)
p=$(cd "$here/.." && pwd -P)
root=$(cd "$p/../../.." && pwd -P)
S=/private/tmp/claude-501/s/022577916842/scratchpad/d1/asm
mkdir -p $S
for v in old new; do
  d=$1; [ $v = new ] && d=$2
  cc -O3 -mcpu=native -ffp-contract=off -std=c11 -I"$d" -I"$p/model" -I"$p" -I"$root/src" -S "$d/pjm.c" -o $S/$v.s
done
norm() { sed -E -e 's/;.*//' -e 's/(BB|LBB|lCPI|LCPI)[0-9]+_[0-9]+/L/g' -e 's/L[A-Za-z]*[0-9_]+/L/g' -e 's/memset_pattern\.[0-9]+/mp/g' | grep -v -e '^[[:space:]]*\.loc' -e '^[[:space:]]*$' ; }
for f in dec_lite dec_mix dec_fast dec_strong enc_lite enc_mix enc_fast enc_strong; do
  awk "/^_$f:/{p=1} p{print} p&&/cfi_endproc/{exit}" $S/old.s | norm > $S/o.$f
  awk "/^_$f:/{p=1} p{print} p&&/cfi_endproc/{exit}" $S/new.s | norm > $S/n.$f
  if cmp -s $S/o.$f $S/n.$f; then echo "$f same $(wc -l < $S/o.$f)"; else echo "$f DIFF $(wc -l < $S/o.$f) $(wc -l < $S/n.$f) $(diff $S/o.$f $S/n.$f | grep -c '^[<>]')"; fi
done
