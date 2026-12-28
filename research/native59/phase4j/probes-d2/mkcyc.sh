#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# mkcyc.sh: build pjcyc (model stage alone, model/pjcyc.c) from a given pjm.c with the bench binaries' flags.
#
# WHAT: model/build.sh builds pjcyc with -O3 only; the CLI binaries use -O3 -mcpu=native -ffp-contract=off
#       (build.sh OPT). Lane D2 compares pjm.c variants on those flags: OUT is built from PJM_C (the model folder's
#       pjm.h and pjm_tables.h are used), EXTRA are further compiler flags (e.g. -DPJM_D2_APT=0).
# WHO:  Claude, 2026-12-24, lane D2 (round 6). New file.
#
# Usage: sh mkcyc.sh PJM_C OUT [EXTRA...]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
model=$here/../model
root=$(cd "$here/../../../.." && pwd)
src=$1
out=$2
shift 2
case "$(uname -s)-$(uname -m)" in
    Darwin-arm64) NATIVE="-mcpu=native" ;;
    *)            NATIVE="-march=native" ;;
esac
cc -std=c11 -O3 $NATIVE -ffp-contract=off -Wall -Wextra -Werror "$@" -I"$model" -I"$root/src" \
    "$model/pjcyc.c" "$src" "$root/src/algo/par.c" -lpthread -o "$out"
