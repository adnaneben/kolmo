#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): test only. Lane HW's two FINAL 1T bench.py sessions (probes-hw/session_hw.sh: lock,
# quiet-request, load1 < 3), opposite arm orders, A/A arm p4j-hw-aa (a copy of p4j-hw), c18 in the same session;
# rows bench/rows-p4j-hw-1.tsv and -2.tsv, then bench/rows-p4j-hw.tsv (both), summaries by probes-hw/hwsum.py.
H=$(cd "$(dirname "$0")/.." && pwd -P)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
T=/private/tmp/claude-501/s/022577916842/scratchpad/hw
L=$H/probes-hw/logs
THR=1 bash "$H/probes-hw/session_hw.sh" f1 "$B/rows-p4j-hw-1.tsv" "$T/sesf1" p4j-r8-fast p4j-hw-fast c18 p4j-hw-aa-fast > "$L/session-final-1.log" 2>&1
THR=1 bash "$H/probes-hw/session_hw.sh" f2 "$B/rows-p4j-hw-2.tsv" "$T/sesf2" p4j-hw-aa-fast c18 p4j-hw-fast p4j-r8-fast > "$L/session-final-2.log" 2>&1
{ cat "$B/rows-p4j-hw-1.tsv"; tail -n +2 "$B/rows-p4j-hw-2.tsv"; } > "$B/rows-p4j-hw.tsv"
for k in 1 2; do echo "== session $k $(grep '^# lock' "$L/session-final-$k.log" | tr '\n' ' ')"; python3 "$H/probes-hw/hwsum.py" "$B/rows-p4j-hw-$k.tsv"; done > "$L/session-final.sum"
cat "$L/session-final.sum"
