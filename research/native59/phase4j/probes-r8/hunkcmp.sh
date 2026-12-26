#!/bin/sh
# CLAUDE 2026-12-26 (lane R8): copy of probes-r7/hunkcmp.sh (lane R7; probes-r6/hunkcmp.sh with the merge commit named). Did a merge
# keep a lane's change exactly?
#   sh probes-r8/hunkcmp.sh PARENT MERGE LANE_BASE LANE_BRANCH FILE...
# For each FILE (relative to research/native59/phase4j) compares the changed lines (+/- lines of git diff -U0, file
# headers dropped) of PARENT..MERGE with those of LANE_BASE..LANE_BRANCH. "identical" means the merge applied the
# lane's hunk bodies and nothing else to that file.
set -u
A=$1; M=$2; B=$3; C=$4; shift 4
T=${TMPDIR:-/tmp}/r8hunk.$$
for f in "$@"; do
    git diff -U0 "$A" "$M" -- "research/native59/phase4j/$f" | grep '^[-+]' | grep -v '^[-+][-+][-+] ' > $T.1
    git diff -U0 "$B" "$C" -- "research/native59/phase4j/$f" | grep '^[-+]' | grep -v '^[-+][-+][-+] ' > $T.2
    if cmp -s $T.1 $T.2; then echo "$f: hunk bodies identical ($(wc -l < $T.1 | tr -d ' ') lines)"
    else echo "$f: DIFFER (merge $(wc -l < $T.1 | tr -d ' ') lines, lane $(wc -l < $T.2 | tr -d ' ') lines)"; fi
done
rm -f $T.1 $T.2
