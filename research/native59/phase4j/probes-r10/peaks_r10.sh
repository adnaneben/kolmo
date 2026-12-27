#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R10): copy of probes-r9/peaks_r9.sh for round 10. Per-file peaks of the integrated p4j-r10
# against the base rebuilt in this session (p4j-r10-b0 = claude/p4j-r9 895f715b, text identical to p4j-r9: the control
# for freshly linked image pages, DC.md) and against the long-used p4j-r9 itself: probes-r7c/peaks.py, 30 panel files,
# policies 7-12, encode and decode, 3 runs alternated, at 1 and 4 threads; probes-r8/pkmin.py summaries (min and max
# over runs). Decision 8 (open): every per-file rise is reported. Waits for the quiet-window log's end and for no
# quiet-request (another lane's FINAL session) before each part.
#   bash probes-r10/peaks_r10.sh
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
L=$H/probes-r10/logs
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || [ -e "$V/native-perf-20261217/bench/locks/quiet-request" ]; do sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
for t in 1 4; do
  for s in d c; do
    qw
    echo "T$t $s start $(date -u +%FT%TZ) load $(ld)"
    python3 -I "$H/probes-r7c/peaks.py" "$L/peaks-r10-T$t-$s.tsv" $s $t 7,8,9,10,11,12 3 "$B/p4j-r10-b0" "$B/p4j-r10" "$B/p4j-r9" > "$L/peaks-r10-T$t-$s.log" 2>&1
    echo "T$t $s end rc=$? $(date -u +%FT%TZ) load $(ld)"
    python3 -I "$H/probes-r8/pkmin.py" "$L/peaks-r10-T$t-$s.tsv" p4j-r10-b0 > "$L/peaks-r10-T$t-$s.min" 2>&1
    python3 -I "$H/probes-r8/pkmin.py" "$L/peaks-r10-T$t-$s.tsv" p4j-r9 > "$L/peaks-r10-T$t-$s.vsr9.min" 2>&1
  done
done
echo "PEAKS DONE $(date -u +%FT%TZ)"
