#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane R4): new file, not Codex code. The one-thread measurement session of lanes/R4.md:
# bench.py (BENCH_REPS=3, median-cycle run of three) on both panels, codecs interleaved so that every old/new pair
# and every rival runs close in time; the p4j-r4 rows (presets, stacking builds, A/A) go to rows-p4j-r4.tsv, the
# rivals and p4j-r3 to rows-rivals-r5.tsv; A/A repeats of p4j-r4 mix and codec 18 at the end. Not official timing.
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
Q=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
export BENCH_REPS=3
R4=$B/rows-p4j-r4.tsv; RV=$B/rows-rivals-r5.tsv
ORDER=${ORDER:-"c18 p4j-r3-mix p4j-r4-mix p4j-r3-fast p4j-r4-fast bsc p4j-r3-lite p4j-r4-lite bzip3 p4j-r4-runs
p4j-r4-strong p4j-r4-auto bsc-e2 bsc-b128e2 bzip3-b128 p4j-r4n-mix p4j-r4np-mix p4j-r4npm-mix p4j-r4n-lite
p4j-r4np-lite p4j-r4npm-lite p4j-r4n-fast p4j-r4np-fast p4j-r4npm-fast p4j-r4-mix-aa c18-aa"}
for panel in quick rest; do
    for c in $ORDER; do
        # wait while a queued timing run is in progress (its last line does not contain " end ")
        while ! tail -1 "$Q" | grep -q ' end '; do sleep 60; done
        case $c in p4j-r4*|c18-aa) rows=$R4 ;; *) rows=$RV ;; esac
        echo "$(date -u +%H:%M:%SZ) $panel $c load=$(sysctl -n vm.loadavg)"
        python3 -B "$B/bench.py" run "$B/panel-$panel.tsv" "$rows" "$c" | grep -v ' ok$' || true
    done
done
echo "SESSION DONE $(date -u +%H:%M:%SZ)"
