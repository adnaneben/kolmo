#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Codec 18 as a black box on lane LS's ledger inputs (R9-measure 6.2's
# method): `build/indep-membench speed FILE 0 1 5` (one thread, best of 5 per stage; its LZP output length gives the bytes
# codec 18 sorts). build/indep-membench is built with `make build/indep-membench` from the repository's Makefile; its
# sources are not opened; the binary is deleted at the end. Run under bench/locks/final-session.lock (plan/ROUND10.md 3.0:
# "LS's c18 membench" is a lock slot). Each file is preceded by the ok.sh check (the caller holds the lock, ok.sh accepts
# an LS owner).
#   c18.sh LOG FILE...
set -u
cd "$(dirname "$0")/../../../.."
LOG=$1; shift
[ -x build/indep-membench ] || nice -n 10 make -s build/indep-membench >/dev/null || { echo "membench build failed"; exit 1; }
for f in "$@"; do
  research/native59/phase4j/probes-ls/ok.sh >/dev/null || { echo "ok.sh refused; stopped" | tee -a "$LOG"; exit 1; }
  echo "# $(date -u +%TZ) load $(uptime | sed 's/.*load averages*: //') T=1" >> "$LOG"
  nice -n 10 build/indep-membench speed "$f" 0 1 5 >> "$LOG" 2>&1
done
