#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only. Part B's gate: pjlpair (fast, column mode 't') of part A (copy A) against
# part A + part B's switches (pb_NAME, copy B; pb_NAME_rev the reverse; pb_aa part A twice) on the five strings
# ROUND9.md names (devstral b0/b1, bf16, hubble, parquet), ROUNDS pairs each. Pairs built by probes-hw/mkpair_hw.sh.
#   sh gateb.sh "NAME..." ROUNDS LOGPREFIX      (the A/A arm runs once, after the first NAME)
set -u
H=/private/tmp/claude-501/s/022577916842/scratchpad/hw
cd /private/tmp/claude-501/s/022577916842/scratchpad/bwt
S="real_devstral_vblk0.gguf.b0 real_devstral_vblk0.gguf.b1 weights__bf16-10mb.b0 img8__hubble.b0 owid_energy.snappy_v2_nodict.parquet.b0"
first=1
for n in $1; do
  arms="$n ${n}_rev"
  [ $first = 1 ] && arms="$arms aa"
  first=0
  for arm in $arms; do
    out="$3-$arm.tsv"
    echo "# start $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" > "$out"
    nice -n 10 "$H/bin/pb_$arm" fast t "$2" $S >> "$out" 2>&1
    echo "# end $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)" >> "$out"
    printf '%s\t%s\n' "$arm" "$(grep '^TOTAL' "$out" | cut -f3-8)"
  done
done
