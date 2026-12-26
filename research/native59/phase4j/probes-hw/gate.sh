#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only. A part gate of lane HW (ROUND9.md): lane DC's pjlpair (paired in-process
# A/B, fast decoder alone) of candidate NAME (probes-hw/mkvar.sh built pair_NAME = base in copy A, candidate in copy B,
# and pair_NAME_rev = candidate in copy A) and the A/A pair (pair_aa), on the given strings (default: all 33
# mkbwt.sh strings of scratchpad/bwt), in each MODE (t column, p plain links, c compact links), ROUNDS pairs each.
# Effect = (fwd - rev) / 2 of the TOTAL's sum-of-minima change (a position bias of copy B cancels).
#   sh gate.sh NAME "t p c" ROUNDS LOGPREFIX [STRINGS...]
set -u
H=/private/tmp/claude-501/s/022577916842/scratchpad/hw
B=/private/tmp/claude-501/s/022577916842/scratchpad/bwt
name=$1; modes=$2; rounds=$3; log=$4; shift 4
cd "$B"
if [ $# -eq 0 ]; then set -- $(ls | grep -v '\.idx$'); fi
for m in $modes; do
  for arm in "$name" "${name}_rev" aa; do
    out="$log-$m-$arm.tsv"
    echo "# start $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" > "$out"
    nice -n 10 "$H/bin/pair_$arm" fast "$m" "$rounds" "$@" >> "$out" 2>&1
    echo "# end $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" >> "$out"
    printf '%s\t%s\t%s\n' "$m" "$arm" "$(grep '^TOTAL' "$out" | cut -f3-8)"
  done
done
