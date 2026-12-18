#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4F): new file, not Codex code. The one-thread session of lanes/R4F.md (cost of the repair):
# bench.py (BENCH_REPS=3) on both panels, p4j-r4 and p4j-r4f back to back per preset (lite, mix, fast), codec 18 in
# the same session, then A/A repeats (r4f mix, r4 mix, codec 18) and r4f's other presets (runs, strong, auto).
# All rows to bench/rows-p4j-r4f.tsv. Not official timing. Waits while the quiet-window log shows a run in progress.
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
Q=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
export BENCH_REPS=3
ROWS=$B/rows-p4j-r4f.tsv
ORDER=${ORDER:-"c18 p4j-r4-mix p4j-r4f-mix p4j-r4-lite p4j-r4f-lite p4j-r4-fast p4j-r4f-fast p4j-r4f-mix-aa
p4j-r4-mix-aa2 c18-aa2 p4j-r4f-runs p4j-r4f-strong p4j-r4f-auto"}
for panel in quick rest; do
    for c in $ORDER; do
        while ! tail -1 "$Q" | grep -q ' end '; do sleep 60; done
        echo "$(date -u +%H:%M:%SZ) $panel $c load=$(sysctl -n vm.loadavg)"
        python3 -B "$B/bench.py" run "$B/panel-$panel.tsv" "$ROWS" "$c" | grep -v ' ok$' || true
    done
done
echo "SESSION DONE $(date -u +%H:%M:%SZ)"
