#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# measure.sh: size and instruction counts of the model stage alone, every block-sorted string, every preset.
#
# WHAT: runs pjdrive -b over BWTDIR/*.b[0-9] once per preset and writes OUTDIR/TAG.PRESET.tsv with the columns
#       name, n, blocks, runs, bytes out, encode instructions per byte, decode instructions per byte.
#       pjdrive checks the round trip of every block; a failure shows as an eighth column and a nonzero status.
#       Instruction counts are development proxies (BRIEF rule 4), not timings.
# WHO:  Claude, 2026-12-17, lane D. New file.
#
# Usage: sh measure.sh BWTDIR OUTDIR [TAG] [PRESET...]     TAG defaults to b32; presets to lite mix fast strong auto
set -u
here=$(cd "$(dirname "$0")" && pwd)
bin="$here/../../../../build/p4j-model"
bwt=$1
out=$2
tag=${3:-b32}
[ $# -ge 3 ] && shift 3 || shift 2
[ $# -gt 0 ] || set -- lite mix fast strong auto
mkdir -p "$out"
status=0
for p in "$@"; do
    nice -n 10 "$bin/pjdrive" -p "$p" -b "$bwt"/*.b[0-9] > "$out/$tag.$p.tsv" || status=3
    echo "$p: $(wc -l < "$out/$tag.$p.tsv" | tr -d ' ') rows, $(grep -c FAILED "$out/$tag.$p.tsv") failed"
done
exit $status
