#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane EL): new file, not Codex code. Lane EL's gate measurement (pjcyc-style, elcyc on the 33
# block-sorted strings) on a quiet machine. Waits until no official timing runs and the other processes' CPU (ps %CPU
# summed outside lane EL's own proof jobs, the process groups in PAUSE) is below LOADMAX - 0.5 cores; then pauses
# lane EL's proof jobs (SIGSTOP to those groups; SIGCONT at the end or when it gives up), waits up to 10 minutes for
# load1 to fall below LOADMAX (default 4; otherwise it resumes them and waits again), and runs probes-el/elab.py for
# each preset with the arms given (base first; an A/A arm), ROUNDS (5) x REPS (3), alternated. Logs and rows in OUT.
#   PAUSE="pgid..." bash probes-el/quietab.sh OUT "fast mix lite" name=bin...
set -u
H=$(cd "$(dirname "$0")" && pwd)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
BWT=/private/tmp/claude-501/s/022577916842/scratchpad/el/bwt
OUT=$1; PRESETS=$2; shift 2
LOADMAX=${LOADMAX:-4}
mkdir -p "$OUT"
cont() { for g in ${PAUSE:-}; do kill -CONT -"$g" 2> /dev/null; done; }
stop() { for g in ${PAUSE:-}; do kill -STOP -"$g" 2> /dev/null; done; }
trap cont EXIT
ld1() { uptime | sed 's/.*load averages*: //' | cut -d' ' -f1 | cut -d. -f1; }
others() { # other processes' CPU in percent (lane EL's paused groups excluded)
  ps -Ao pgid=,pcpu= | awk -v ex=" ${PAUSE:-} " '{ if (index(ex, " " $1 " ") == 0) s += $2 } END { printf "%d", s }'
}
while :; do
  if ! tail -1 $V/evidence/quiet-window.log | grep -q ' end '; then echo "# wait: timing $(date -u +%H:%MZ)"; sleep 60; continue; fi
  o=$(others)
  if [ "$o" -ge $((LOADMAX * 100 - 50)) ]; then echo "# wait: others ${o}% load $(uptime | sed 's/.*load averages*: //') $(date -u +%H:%MZ)"; sleep 60; continue; fi
  stop; k=0
  while [ "$(ld1)" -ge "$LOADMAX" ] && [ $k -lt 10 ]; do sleep 60; k=$((k+1)); done
  if [ "$(ld1)" -lt "$LOADMAX" ]; then break; fi
  echo "# gave up waiting with jobs paused: load $(uptime | sed 's/.*load averages*: //') $(date -u +%H:%MZ)"; cont; sleep 300
done
echo "# start $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //') others $(others)%"
for p in $PRESETS; do
  python3 "$H/elab.py" "$OUT/ab-$p.tsv" "$p" ${ROUNDS:-5} ${REPS:-3} "$@" -- "$BWT"/*.b[0-9] > "$OUT/ab-$p.log" 2>&1
  tail -n 4 "$OUT/ab-$p.log"
done
echo "# end $(date -u +%FT%TZ) load $(uptime | sed 's/.*load averages*: //')"
