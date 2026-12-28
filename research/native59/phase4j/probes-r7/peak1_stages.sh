#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7): new file, not Codex code. Exact per-run decoder peaks (bytes, not MiB with two decimals)
# for the cases where peaks_r7.sh showed p4j-r7 above p4j-r6fix: each stage binary and the A/A copy, alternated K times
# (probes-r7/peak1_r7.sh), max over the runs per binary, in KiB. THREADS as peak1.sh (default 1).
#   sh peak1_stages.sh "FILE POLICY" ...
here=$(cd "$(dirname "$0")" && pwd)
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin
for a in "$@"; do
  set -- $a
  echo "# $(basename "$1") p$2 T=${THREADS:-1} K=${K:-5} load $(sysctl -n vm.loadavg)"
  nice -n 10 sh "$here/peak1_r7.sh" "$1" "$2" $B/p4j-r6fix $B/p4j-r6fix-aa $B/p4j-r7-s1 $B/p4j-r7-s2 $B/p4j-r7-s3 $B/p4j-r7 |
    awk '{k=$1; if ($4>r[k]) r[k]=$4; if ($6>f[k]) f[k]=$6; o[k]=o[k] " " $2}
         END {for (k in r) printf "%-14s rss %d KiB fp %d KiB%s\n", k, r[k]/1024, f[k]/1024, o[k]}' | sort
done
