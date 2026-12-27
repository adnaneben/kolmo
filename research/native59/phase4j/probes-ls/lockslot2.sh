#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Lane LS's second lock slot: the phase4j side of the ledger and
# the gate reading under the same quiet conditions as codec 18's membench (the first ladder and gate ran at load1 4-6
# while other lanes' proof suites ran; codec 18 ran at 1.3-1.9 inside the first slot). Same lock and quiet-request rules as
# lockslot.sh. Runs chain.sh gate then chain.sh ladder with LS_TAG=-quiet (logs/gate-quiet.log, logs/ladder-quiet.log).
#   lockslot2.sh
set -u
cd "$(dirname "$0")"
O=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217
K=$O/bench/locks
ls "$K"/*-wants-4T >/dev/null 2>&1 && { echo "a lane wants 4T; not taking the lock"; exit 1; }
[ ! -e "$K/quiet-request" ] || { echo "quiet request of another lane: $(cat "$K/quiet-request")"; exit 1; }
mkdir "$K/final-session.lock" 2>/dev/null || { echo "lock held: $(cat "$K/final-session.lock/owner")"; exit 1; }
echo "LS $(date -u +%FT%TZ) lane LS 1T sorter ladder and gate reading (quiet conditions for the ledger)" > "$K/final-session.lock/owner"
echo "LS $(date -u +%FT%TZ): lane LS 1T sorter timings; please start no new jobs" > "$K/quiet-request"
trap 'rm -f "$K/quiet-request"; rm -rf "$K/final-session.lock"; echo "# lock released $(date -u +%TZ)"' EXIT
echo "# lock taken $(date -u +%TZ) load $(sysctl -n vm.loadavg)"
LS_TAG=-quiet bash chain.sh gate
echo "# gate done $(date -u +%TZ) load $(sysctl -n vm.loadavg)"
LS_TAG=-quiet bash chain.sh ladder
echo "# ladder done $(date -u +%TZ) load $(sysctl -n vm.loadavg)"
