#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# mkel.sh: build elcyc (the PJM model encoder alone, probes-el/elcyc.c) from a given pjm.c with the bench binaries'
#          flags (-O3 -mcpu=native -ffp-contract=off, as build.sh OPT and probes-d2/mkcyc.sh).
# WHO:  Claude, 2026-12-26, lane EL (round 8). New file (probes-d2/mkcyc.sh with elcyc.c in place of pjcyc.c).
#
# Usage: sh mkel.sh PJM_C OUT [EXTRA...]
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
    "$here/elcyc.c" "$src" "$root/src/algo/par.c" -lpthread -o "$out"
