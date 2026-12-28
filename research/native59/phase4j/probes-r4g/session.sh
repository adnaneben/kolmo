#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4G): new file, not Codex code. The one-thread session of lanes/R4G.md: bench.py
# (BENCH_REPS=3) on both panels, p4j-r4f-mix and p4j-r4g-mix back to back, then an A/A repeat (p4j-r4f-mix-aa) to
# show the session's noise. Rows to bench/rows-p4j-r4g.tsv. Not official timing. Waits while the quiet-window log
# shows a run in progress. Adapted from probes-r4f/session.sh.
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
Q=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
export BENCH_REPS=3
ROWS=$B/rows-p4j-r4g.tsv
ORDER=${ORDER:-"p4j-r4f-mix p4j-r4g-mix p4j-r4f-mix-aa"}
for panel in quick rest; do
    for c in $ORDER; do
        while ! tail -1 "$Q" | grep -q ' end '; do sleep 60; done
        echo "$(date -u +%H:%M:%SZ) $panel $c load=$(sysctl -n vm.loadavg)"
        python3 -B "$B/bench.py" run "$B/panel-$panel.tsv" "$ROWS" "$c" | grep -v ' ok$' || true
    done
done
echo "SESSION DONE $(date -u +%H:%M:%SZ)"
