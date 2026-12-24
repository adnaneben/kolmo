#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): model/test.sh's pjtest steps with the pjtest builds of `build.sh pjtest DIR` (every
# decode also through pjm_dec_links(), pjlinks.c): seeds, roundtrip, corrupt, the 4 KiB-segment steps, and their
# ASan+UBSan twins, with model/test.sh's counts. One log per step in LOGDIR; the last line of each is PASS or FAIL,
# the line before it pjlinks.c's PJLINKS totals.
#   sh pjtest_links.sh DIR BWTDIR LOGDIR [STEP...]
set -u
bin=$1; bwt=$2; logs=$3; shift 3
[ $# -gt 0 ] || set -- seeds roundtrip corrupt seg-segments seg-seeds seg-corrupt san-seeds san-corrupt \
                       san-seg-segments san-seg-seeds san-seg-corrupt san-roundtrip
mkdir -p "$logs"
status=0
for step in "$@"; do
    case $step in
        seeds)         nice -n 10 "$bin/pjtest" seeds 4000 64 > "$logs/$step.log" 2>&1 ;;
        roundtrip)     nice -n 10 "$bin/pjtest" roundtrip "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        corrupt)       nice -n 10 "$bin/pjtest" corrupt 300 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        san-seeds)     nice -n 10 "$bin/pjtest-san" seeds 4000 64 > "$logs/$step.log" 2>&1 ;;
        san-roundtrip) nice -n 10 "$bin/pjtest-san" roundtrip "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        san-corrupt)   nice -n 10 "$bin/pjtest-san" corrupt 300 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        seg-segments)  nice -n 10 "$bin/pjtest-seg" segments 600 > "$logs/$step.log" 2>&1 ;;
        seg-seeds)     nice -n 10 "$bin/pjtest-seg" seeds 2000 64 > "$logs/$step.log" 2>&1 ;;
        seg-corrupt)   nice -n 10 "$bin/pjtest-seg" corrupt 300 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        san-seg-segments) nice -n 10 "$bin/pjtest-seg-san" segments 200 > "$logs/$step.log" 2>&1 ;;
        san-seg-seeds)    nice -n 10 "$bin/pjtest-seg-san" seeds 1000 32 > "$logs/$step.log" 2>&1 ;;
        san-seg-corrupt)  nice -n 10 "$bin/pjtest-seg-san" corrupt 100 "$bwt"/*.b[0-9] > "$logs/$step.log" 2>&1 ;;
        *) echo "pjtest_links.sh: unknown step $step"; exit 1 ;;
    esac
    rc=$?
    last=$(tail -1 "$logs/$step.log")
    echo "$step: rc=$rc $last; $(grep PJLINKS "$logs/$step.log" | tail -1)"
    [ "$rc" = 0 ] && [ "$last" = PASS ] || status=3
done
exit $status
