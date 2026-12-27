#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file. Step 0: build sc0.c with the bench binaries' flags and run it on the panel's
# files of 1 MiB or more (webster is the cold 41 MB case), nice 10, one thread. Refuses while an official timing runs.
#   sh probes-sc/sc0.sh            (REPS=7 by default)
set -eu
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
S=${SC_SCRATCH:-/private/tmp/claude-501/s/022577916842/scratchpad/sc}
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running" >&2; exit 3; }
here=$(cd "$(dirname "$0")" && pwd); root=$(cd "$here/../../../.." && pwd)
mkdir -p "$S"
nice -n 10 cc -std=c11 -O3 -mcpu=native -ffp-contract=off -Wall -Wextra -I"$here/.." -I"$root/src" "$here/sc0.c" -o "$S/sc0"
awk -F'\t' '$3>=1048576{print $4}' "$V/levels-speed-20261216/files.tsv" | xargs nice -n 10 "$S/sc0" -r "${REPS:-7}"
