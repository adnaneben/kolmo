#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SQ): new file, measurement hygiene only. Every 30 s until LOG has "slot2 done": the UTC time,
# load averages and every process above 50% CPU that is not one of SQ's bench arms or c18 (other lanes' jobs).
#   sh probes-sq/others_sq.sh SLOT2_LOG OUT
while ! grep -q "slot2 done" "$1"; do
  echo "$(date -u +%H:%M:%SZ) load $(uptime | sed 's/.*load averages*: //')" >> "$2"
  ps -Ao pcpu,comm -r | awk 'NR>1 && $1>50' | grep -vE "bench/bin/(p4j-r9|p4j-sq)" | sed 's/^/  other /' >> "$2"
  sleep 30
done
