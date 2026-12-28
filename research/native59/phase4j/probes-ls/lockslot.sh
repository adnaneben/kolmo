#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Lane LS's one lock slot (plan/ROUND10.md 3.0): takes
# bench/locks/final-session.lock atomically (mkdir; owner "LS <UTC>"), refuses while any *-wants-4T file or another
# lane's quiet request exists, writes a quiet request, then runs (1) codec 18 as a black box on the ledger inputs
# (c18.sh), (2) bsc's documented -b block sizes (bsccurve.sh), (3) the 1T bench.py session of p4j-ls with p4j-r9
# back to back (R7C's session.sh: every arm of a file back to back; A/A arms p4j-ls-aa lite and fast). Releases the lock
# and the quiet request on exit, whatever happens.
#   lockslot.sh
set -u
cd "$(dirname "$0")"
H=$(pwd -P)
O=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217
K=$O/bench/locks
IN=/private/tmp/claude-501/s/022577916842/scratchpad/ls/in
S=/private/tmp/claude-501/s/022577916842/scratchpad/ls
ls "$K"/*-wants-4T >/dev/null 2>&1 && { echo "a lane wants 4T; not taking the lock"; exit 1; }
[ ! -e "$K/quiet-request" ] || { echo "quiet request of another lane: $(cat "$K/quiet-request")"; exit 1; }
mkdir "$K/final-session.lock" 2>/dev/null || { echo "lock held: $(cat "$K/final-session.lock/owner")"; exit 1; }
echo "LS $(date -u +%FT%TZ) lane LS FINAL 1T: c18 membench, bsc -b curve, bench.py session p4j-ls / p4j-r9" > "$K/final-session.lock/owner"
echo "LS $(date -u +%FT%TZ): lane LS FINAL 1T session; please start no new jobs" > "$K/quiet-request"
trap 'rm -f "$K/quiet-request"; rm -rf "$K/final-session.lock"; echo "# lock released $(date -u +%TZ)"' EXIT
echo "# lock taken $(date -u +%TZ) load $(sysctl -n vm.loadavg)"
bash c18.sh "$H/logs/c18.log" $(cat "$IN/sizes.txt") \
  /Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/formats/sqlite/corpus/dev/users_noindex_16k.db \
  /Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/impact/corpus/dev/tar__canterbury
echo "# c18 done $(date -u +%TZ) load $(sysctl -n vm.loadavg)"
bash bsccurve.sh "$H/logs/bsc.tsv" 2 "$IN/webster_whole" "$IN/akiyo_whole" "$IN/pfctext_whole"
echo "# bsc done $(date -u +%TZ) load $(sysctl -n vm.loadavg)"
B=$O/bench
THR=1 bash ../probes-r7c/session.sh "$B/rows-p4j-ls.tsv" "$S/sess" \
  p4j-r9-runs p4j-ls-runs p4j-r9-lite p4j-ls-lite p4j-r9-mix p4j-ls-mix p4j-r9-fast p4j-ls-fast \
  p4j-r9-strong p4j-ls-strong p4j-r9-auto p4j-ls-auto p4j-ls-aa-lite p4j-ls-aa-fast > "$H/logs/bench-session.log" 2>&1
echo "# bench done $(date -u +%TZ) load $(sysctl -n vm.loadavg)"
