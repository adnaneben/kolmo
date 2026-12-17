#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# test.sh: run every test of the PJM model probe and say what passed.
#
# WHAT: six steps, each one pjtest run (see pjtest.c for what a run checks):
#         seeds          4000 generated inputs of 0..4096 bytes and 64 of 131072..400000 bytes, 5 presets
#         roundtrip      every block-sorted string in BWTDIR, 5 presets, capacity checks up to 8 MiB
#         corrupt        300 damaged streams per block-sorted string
#         san-seeds, san-corrupt, san-roundtrip    the same under AddressSanitizer + UndefinedBehaviorSanitizer
#       Each step writes LOGDIR/STEP.log; the last line of a log is PASS or FAIL.
# WHO:  Claude, 2026-12-17, lane D. New file.
#
# Usage: sh test.sh BWTDIR LOGDIR [STEP...]     (default: all six steps, in the order above)
#        BWTDIR is what mkbwt.sh wrote. Needs sh build.sh first.
# The sanitizer round trip over the whole panel is the long one (tens of minutes); every step runs at nice 10.
# Exit status: 0 when every requested step ended in PASS.
set -u
here=$(cd "$(dirname "$0")" && pwd)
bin="$here/../../../../build/p4j-model"
bwt=$1
logs=$2
shift 2
[ $# -gt 0 ] || set -- seeds roundtrip corrupt san-seeds san-corrupt san-roundtrip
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
        *) echo "test.sh: unknown step $step"; exit 1 ;;
    esac
    rc=$?
    last=$(tail -1 "$logs/$step.log")
    echo "$step: rc=$rc $last ($(grep -c '^ok ' "$logs/$step.log") ok lines, $(grep -c '^FAIL' "$logs/$step.log") FAIL lines)"
    [ "$rc" = 0 ] && [ "$last" = PASS ] || status=3
done
exit $status
