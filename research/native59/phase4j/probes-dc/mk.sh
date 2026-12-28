#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# mk.sh: build pjlcyc (probes-dc/pjlcyc.c) from a given pjm.c with the bench binaries' flags (-O3 -mcpu=native
# -ffp-contract=off, as probes-d2/mkcyc.sh). EXTRA are further compiler flags (-D switches).
# WHO: Claude, 2026-12-26, lane DC (round 8). New file.
# Usage: sh mk.sh PJM_C OUT [EXTRA...]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
model=$here/../model
root=$(cd "$here/../../../.." && pwd)
src=$1
out=$2
shift 2
nice -n 10 cc -std=c11 -O3 -mcpu=native -ffp-contract=off -Wall -Wextra -Werror "$@" -I"$model" -I"$root/src" \
    "$here/pjlcyc.c" "$src" "$root/src/algo/par.c" -lpthread -o "$out"
