#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# mkrep.sh: build lcreplay (probes-lc/lcreplay.c) with a recording copy (lcrec.py) of a given pjm.c, bench flags
#           (-O3 -mcpu=native -ffp-contract=off, as probes-el/mkel.sh). Refuses to build while an official timing
#           runs (quiet-window log without " end " on its last line).
# WHO:  Claude, 2026-12-27, lane LC (round 10). New file.
# Usage: sh mkrep.sh PJM_C OUT_BIN SCRATCH_DIR
set -eu
here=$(cd "$(dirname "$0")" && pwd)
model=$here/../model
root=$(cd "$here/../../../.." && pwd)
tail -1 /Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/evidence/quiet-window.log | grep -q ' end ' ||
    { echo "mkrep: official timing running" >&2; exit 9; }
python3 "$here/lcrec.py" "$1" "$3/pjm_rec.c"
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) NATIVE="-mcpu=native" ;;
    *)            NATIVE="-march=native" ;;
esac
nice -n 10 cc -std=c11 -O3 $NATIVE -ffp-contract=off -Wall -Wextra -Werror -I"$model" -I"$root/src" \
    "$here/lcreplay.c" "$3/pjm_rec.c" "$root/src/algo/par.c" -lpthread -o "$2"
