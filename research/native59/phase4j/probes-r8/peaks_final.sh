#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane R8): new file, not Codex code. Per-file peaks of the final p4j-r8 (a799dd38, text = the layout
# candidate L2) against the base rebuilt in this session (p4j-r8-b0, same text as p4j-r7c; lane DC found that a freshly
# linked binary reads +16 KiB against the long-used p4j-r7c, so b0 is the control) and the merge build p4j-r8-s4
# (2a4dd824, bf_emit_counted() inline): probes-r7c/peaks.py, 30 panel files, policies 7-12, encode and decode, 3 runs
# alternated, at 1 and 4 threads; probes-r7c/pksum.py summaries (max over runs) and probes-r8/pkmin.py (min and max over
# runs: single runs of every binary read about +512 KiB at random, a system effect; see pkmin.py). Decision 8 (open): every per-file rise is reported.
#   bash probes-r8/peaks_final.sh
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
L=$H/probes-r8/logs
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
for t in 1 4; do
  for s in c d; do
    qw
    echo "T$t $s start $(date -u +%FT%TZ) load $(ld)"
    python3 -I "$H/probes-r7c/peaks.py" "$L/peaks-final-T$t-$s.tsv" $s $t 7,8,9,10,11,12 3 "$B/p4j-r8-b0" "$B/p4j-r8" "$B/p4j-r8-s4" > "$L/peaks-final-T$t-$s.log" 2>&1
    echo "T$t $s end rc=$? $(date -u +%FT%TZ) load $(ld)"
    python3 -I "$H/probes-r7c/pksum.py" "$L/peaks-final-T$t-$s.tsv" p4j-r8-b0 > "$L/peaks-final-T$t-$s.sum" 2>&1
    python3 -I "$H/probes-r8/pkmin.py" "$L/peaks-final-T$t-$s.tsv" p4j-r8-b0 > "$L/peaks-final-T$t-$s.min" 2>&1
  done
done
echo "PEAKS DONE $(date -u +%FT%TZ)"
