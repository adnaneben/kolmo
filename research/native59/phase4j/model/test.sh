#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# test.sh: run every test of the PJM model probe and say what passed.
#
# WHAT: thirteen steps, each one pjtest run (see pjtest.c for what a run checks) except `tables`:
#         tables         CLAUDE 2026-12-18 (lane Q): pjm_tables.h equals what gentables prints
#         seeds          4000 generated inputs of 0..4096 bytes and 64 of 131072..400000 bytes, 5 presets
#         roundtrip      every block-sorted string in BWTDIR, 5 presets, capacity checks up to 8 MiB
#         corrupt        300 damaged streams per block-sorted string
#         san-seeds, san-corrupt, san-roundtrip    the same under AddressSanitizer + UndefinedBehaviorSanitizer
#         CLAUDE 2026-12-17 (lane G): seg-segments, seg-seeds, seg-corrupt and their san- twins: the same tests
#         (and the segment-table tests) in the 4 KiB-segment build pjtest-seg, where every K = 1..8 occurs
#       Each step writes LOGDIR/STEP.log; the last line of a log is PASS or FAIL.
# WHO:  Claude, 2026-12-17, lane D. New file.
#
# Usage: sh test.sh BWTDIR LOGDIR [STEP...]     (default: all thirteen steps)
#        BWTDIR is what mkbwt.sh wrote. Needs sh build.sh first.
# The sanitizer round trip over the whole panel is the long one (tens of minutes); every step runs at nice 10.
# Exit status: 0 when every requested step ended in PASS.
set -u
here=$(cd "$(dirname "$0")" && pwd)
bin="$here/../../../../build/p4j-model"
bwt=$1
logs=$2
shift 2
[ $# -gt 0 ] || set -- tables seeds roundtrip corrupt seg-segments seg-seeds seg-corrupt san-seeds san-corrupt \
                       san-seg-segments san-seg-seeds san-seg-corrupt san-roundtrip
mkdir -p "$logs"
status=0
for step in "$@"; do
    case $step in
        # CLAUDE 2026-12-18 (lane Q): the committed pjm_tables.h must be what gentables prints (pjm.c, CONSTANT TABLES)
        tables)        { "$bin/gentables" > "$logs/pjm_tables.h" && cmp "$logs/pjm_tables.h" "$here/pjm_tables.h" &&
                         echo "ok pjm_tables.h equals gentables' output" && echo PASS || echo FAIL; } > "$logs/$step.log" 2>&1 ;;
        seeds)         nice -n 10 "$bin/pjtest" seeds 4000 64 > "$logs/$step.log" 2>&1 ;;
        roundtrip)     nice -n 10 "$bin/pjtest" roundtrip "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        corrupt)       nice -n 10 "$bin/pjtest" corrupt 300 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        san-seeds)     nice -n 10 "$bin/pjtest-san" seeds 4000 64 > "$logs/$step.log" 2>&1 ;;
        san-roundtrip) nice -n 10 "$bin/pjtest-san" roundtrip "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        san-corrupt)   nice -n 10 "$bin/pjtest-san" corrupt 300 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        # CLAUDE 2026-12-17 (lane G): segmented streams (4 KiB segments, every K = 1..8), natively and sanitized
        seg-segments)  nice -n 10 "$bin/pjtest-seg" segments 600 > "$logs/$step.log" 2>&1 ;;
        seg-seeds)     nice -n 10 "$bin/pjtest-seg" seeds 2000 64 > "$logs/$step.log" 2>&1 ;;
        seg-corrupt)   nice -n 10 "$bin/pjtest-seg" corrupt 300 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        san-seg-segments) nice -n 10 "$bin/pjtest-seg-san" segments 200 > "$logs/$step.log" 2>&1 ;;
        san-seg-seeds)    nice -n 10 "$bin/pjtest-seg-san" seeds 1000 32 > "$logs/$step.log" 2>&1 ;;
        san-seg-corrupt)  nice -n 10 "$bin/pjtest-seg-san" corrupt 100 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        *) echo "test.sh: unknown step $step"; exit 1 ;;
    esac
    rc=$?
    last=$(tail -1 "$logs/$step.log")
    echo "$step: rc=$rc $last ($(grep -c '^ok ' "$logs/$step.log") ok lines, $(grep -c '^FAIL' "$logs/$step.log") FAIL lines)"
    [ "$rc" = 0 ] && [ "$last" = PASS ] || status=3
done
exit $status
