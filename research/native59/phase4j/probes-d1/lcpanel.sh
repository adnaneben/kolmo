#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-24 (lane D1): the link differential on a file list (default: the 30-file panel). Every file is encoded
# by the base binary (p4j-r6p0) at each policy, then decoded at THREADS (default 1) by LINKCLI (build.sh linkcli), whose
# frame decoder checks every block it decodes through the links (linkdiff.c); one line per case with the decode's
# verdict, exactness and the LINKDIFF totals of that decode.
#   sh lcpanel.sh LINKCLI [POLICIES] [LIST.tsv]
S=/private/tmp/claude-501/s/022577916842/scratchpad/d1/lcp$$
mkdir -p $S
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/bin/p4j-r6p0
LC=$1; POLS=${2:-"7 8 9 10 11 12"}; LIST=${3:-/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/levels-speed-20261216/files.tsv}
T=${THREADS:-1}
while IFS="$(printf '\t')" read fam kind bytes path; do
  for p in $POLS; do
    KW_THREADS=1 KW_POLICY=$p $B c "$path" $S/x.p >/dev/null 2>&1 || { echo "ENCFAIL $path $p"; continue; }
    KW_THREADS=$T nice -n 10 $LC d $S/x.p $S/x.d 2>$S/err >/dev/null; rc=$?
    cmp -s "$path" $S/x.d && ok=ok || ok=BAD
    echo "$(basename "$path") $p rc $rc $ok $(grep LINKDIFF $S/err | tr '\n' ' ')"
  done
done < $LIST
rm -rf $S
