#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# ffzsum.sh: one summary line per ffz run pair (CLAUDE 2026-12-27 (verify:R10-review), new file, test only).
#   sh ffzsum.sh MUT OUTDIR    (OUTDIR holds ffz-base-{1,2}.log and ffz-r10-{1,2}.log from verify.sh ffz)
m=$1; d=$2
for s in 1 2; do
  b=$d/ffz-base-$s.log; r=$d/ffz-r10-$s.log
  if cmp -s "$b" "$r"; then same=SAME; else same=DIFF; fi
  printf 'ffz MUT=%s seed %s: %s; base %s lines sha256 %s; r10 %s lines sha256 %s; %s; FAIL lines %s; accepted mutated %s\n' \
    "$m" "$s" "$same" "$(wc -l < "$b" | tr -d ' ')" "$(shasum -a 256 "$b" | cut -c1-16)" "$(wc -l < "$r" | tr -d ' ')" \
    "$(shasum -a 256 "$r" | cut -c1-16)" "$(tail -n 1 "$r")" "$(grep -c '^FAIL' "$r")" "$(grep '^M ' "$r" | grep -c ' rc=0 ')"
done
