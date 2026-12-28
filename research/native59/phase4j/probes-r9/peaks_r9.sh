#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane R9): new file, not Codex code (probes-r8/peaks_final.sh for round 9). Per-file peaks of the
# integrated p4j-r9 against the base rebuilt in this session (p4j-r9-b0 = claude/p4j-r8 8e55f739, text identical to
# p4j-r8: the control for "freshly linked" image pages, DC.md) and against the long-used p4j-r8 itself:
# probes-r7c/peaks.py, 30 panel files, policies 7-12, encode and decode, 3 runs alternated, at 1 and 4 threads;
# probes-r8/pkmin.py summaries (min and max over runs). Lane HW found its decoder one 16 KiB page higher than p4j-r8 on
# 24 of 30 files at 1T, partly from the binary's NAME (ld64 writes it into the ad-hoc signature); the round's task asks
# to re-check under the integration binary's own name, which is what p4j-r9 vs p4j-r9-b0 does (both freshly linked
# today, different names) and p4j-r9 vs p4j-r8. Decision 8 (open): every per-file rise is reported.
#   bash probes-r9/peaks_r9.sh
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
B=$V/native-perf-20261217/bench/bin
H=$(cd "$(dirname "$0")/.." && pwd -P)
L=$H/probes-r9/logs
qw() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || [ -e "$V/native-perf-20261217/bench/locks/quiet-request" ]; do sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
for t in 1 4; do
  for s in d c; do
    qw
    echo "T$t $s start $(date -u +%FT%TZ) load $(ld)"
    python3 -I "$H/probes-r7c/peaks.py" "$L/peaks-r9-T$t-$s.tsv" $s $t 7,8,9,10,11,12 3 "$B/p4j-r9-b0" "$B/p4j-r9" "$B/p4j-r8" > "$L/peaks-r9-T$t-$s.log" 2>&1
    echo "T$t $s end rc=$? $(date -u +%FT%TZ) load $(ld)"
    python3 -I "$H/probes-r8/pkmin.py" "$L/peaks-r9-T$t-$s.tsv" p4j-r9-b0 > "$L/peaks-r9-T$t-$s.min" 2>&1
    python3 -I "$H/probes-r8/pkmin.py" "$L/peaks-r9-T$t-$s.tsv" p4j-r8 > "$L/peaks-r9-T$t-$s.vsr8.min" 2>&1
  done
done
echo "PEAKS DONE $(date -u +%FT%TZ)"
