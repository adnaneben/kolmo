#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only. Part C's walk A/B (probes-hw/walkab_hw.c, built into $H/bin/walkab_hw) on
# devstral's two 20,355,472-byte halves (the two column-path blocks of the panel above 2^24 rows; scratch copies made
# with head/tail from the corpus file), at THREADS 1 and 4, REPS pairs each, load in the log.
#   sh partc.sh REPS LOG
H=/private/tmp/claude-501/s/022577916842/scratchpad/hw
{
  echo "# start $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)"
  for t in 1 4; do for h in h0 h1; do nice -n 10 "$H/bin/walkab_hw" "$H/data/devstral.$h" "$1" $t; done; done
  echo "# end $(date -u +%FT%TZ) load $(sysctl -n vm.loadavg)"
} > "$2" 2>&1
cat "$2"
