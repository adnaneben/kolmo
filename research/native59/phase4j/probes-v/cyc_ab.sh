#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane V): new file, not Codex code. Sort-only A/B in cycles: for every FILE, ROUNDS rounds of
# (base, new) or (new, base) alternately, each one process `VAB one base|new T FILE` under /usr/bin/time -l; prints
# per file the minimum "cycles elapsed" per byte of each arm and the change. The cycle count of a process moves less
# with the machine's load than its wall time, but still moves (shared caches): a development hint, not timing.
#   cyc_ab.sh VAB T ROUNDS FILE...      (SB_CAP as for vab; default 64 MiB)
set -u
VAB=$1; T=$2; R=$3; shift 3
for f in "$@"; do
  n=$(stat -f %z "$f"); cap=${SB_CAP:-67108864}; [ "$n" -gt "$cap" ] && n=$cap
  bb=""; nb=""
  for r in $(seq 1 "$R"); do
    if [ $((r % 2)) -eq 1 ]; then arms="base new"; else arms="new base"; fi
    for a in $arms; do
      c=$( { /usr/bin/time -l "$VAB" one "$a" "$T" "$f" >/dev/null; } 2>&1 | awk '/cycles elapsed/{print $1}')
      if [ "$a" = base ]; then bb="$bb $c"; else nb="$nb $c"; fi
    done
  done
  python3 -c "
import sys
b=min(int(x) for x in '$bb'.split()); v=min(int(x) for x in '$nb'.split()); n=$n
print('%-34s n=%9d T=%s base %7.2f new %7.2f c/B (%+.1f%%)  [%s rounds]'%('$(basename "$f")'[:34],n,'$T',b/n,v/n,(v/b-1)*100,'$R'))"
done
