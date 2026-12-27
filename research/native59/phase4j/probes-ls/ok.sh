#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code (lane IP's probes-ip/ok.sh, one test added). Exit 0 when a
# development job of lane LS may start: the official timing window has ended (last line of evidence/quiet-window.log
# contains " end "), no lane asked for quiet (bench/locks/quiet-request absent) and no other lane holds the final-session
# lock (a FINAL bench.py / pw.py session is running). Prints the time, the load and the lock directory either way.
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
L=$V/native-perf-20261217/bench/locks
echo "ok.sh $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') locks: $(ls "$L" | tr '\n' ' ')"
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "ok.sh: official timing running" >&2; exit 1; }
# a quiet request of lane LS itself (written for its own lock slot) does not stop LS's jobs
[ ! -e "$L/quiet-request" ] || grep -q '^LS ' "$L/quiet-request" || { echo "ok.sh: quiet requested: $(cat "$L/quiet-request")" >&2; exit 1; }
if [ -d "$L/final-session.lock" ] && ! grep -q '^LS' "$L/final-session.lock/owner" 2>/dev/null; then
  echo "ok.sh: final session of $(cat "$L/final-session.lock/owner" 2>/dev/null)" >&2; exit 1
fi
exit 0
