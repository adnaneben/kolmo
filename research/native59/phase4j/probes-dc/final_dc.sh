#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane DC): new file, test only. Lane DC's final 1T sessions under the shared lock (ROUND8.md 3.0):
# waits until the lock is free, no *-wants-4T file exists, the quiet window has ended and load1 < LOADMAX (default 6);
# takes bench/locks/final-session.lock (mkdir), pauses this lane's own proof jobs (process group PAUSE_PGID, if
# given), runs two bench.py sessions (probes-r7c/session.sh, BENCH_REPS=3, 30 files; lite, mix, fast of p4j-r7c and
# p4j-dc, A/A arm p4j-r7c-aa last; session 1 base first, session 2 p4j-dc first) and pw_dc.py at one thread, then
# releases the lock and resumes the proof jobs. MODE=pw4: only pw_dc.py at four threads (the 4T guard).
#   PAUSE_PGID=N [MODE=pw4] bash final_dc.sh OUTDIR
set -u
B=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench
Q=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log
H=$(cd "$(dirname "$0")/.." && pwd -P)
out=$1; mkdir -p "$out"
lock=$B/locks/final-session.lock
max=${LOADMAX:-6}
while :; do
  l1=$(sysctl -n vm.loadavg | awk '{print $2}')
  w=$(find "$B/locks" -maxdepth 1 -name '*-wants-4T' | wc -l)
  if [ ! -d "$lock" ] && [ "$w" -eq 0 ] && tail -n 1 "$Q" | grep -q " end " && awk -v a="$l1" -v b="$max" 'BEGIN{exit !(a<b)}'; then
    if mkdir "$lock" 2>/dev/null; then break; fi
  fi
  sleep 5
done
echo "lane DC $(date -u +%FT%TZ) final ${MODE:-1T sessions (bench.py x2, pw 1T)}" > "$lock/owner"
[ -n "${PAUSE_PGID:-}" ] && kill -STOP -"$PAUSE_PGID" 2>/dev/null
trap '[ -n "${PAUSE_PGID:-}" ] && kill -CONT -"$PAUSE_PGID" 2>/dev/null; rm -rf "$lock"' EXIT
echo "# lock taken $(date -u +%FT%TZ) $(uptime | sed 's/.*load averages*: //')" | tee -a "$out/final.log"
sleep 60   # let the paused jobs' load decay
if [ "${MODE:-}" = pw4 ]; then
  python3 "$H/probes-dc/pw_dc.py" 4 "$out/pw-T4.tsv" "$out/pw4" > "$out/pw4.log" 2>&1
  echo "# lock released $(date -u +%FT%TZ) $(uptime | sed 's/.*load averages*: //')" | tee -a "$out/final.log"
  exit 0
fi
A="p4j-r7c-lite p4j-r7c-mix p4j-r7c-fast"; D="p4j-dc-lite p4j-dc-mix p4j-dc-fast"; AA="p4j-r7c-aa-lite p4j-r7c-aa-mix p4j-r7c-aa-fast"
THR=1 bash "$H/probes-r7c/session.sh" "$B/rows-p4j-dc.tsv" "$out/s1" $A $D $AA > "$out/session1.log" 2>&1
THR=1 bash "$H/probes-r7c/session.sh" "$B/rows-p4j-dc-2.tsv" "$out/s2" $D $A $AA > "$out/session2.log" 2>&1
python3 "$H/probes-dc/pw_dc.py" 1 "$out/pw-T1.tsv" "$out/pw1" > "$out/pw1.log" 2>&1
echo "# lock released $(date -u +%FT%TZ) $(uptime | sed 's/.*load averages*: //')" | tee -a "$out/final.log"
