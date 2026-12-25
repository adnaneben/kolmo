#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-25 (lane R7C): new file, not Codex code. Builds the bench command line (bench/wrappers/p4b1.c via cli.c,
# the flags of build.sh cli's native p4j-* and of bench/bin/p4j-r7: -O3 -mcpu=native -ffp-contract=off, default
# policy B4_PJM_MIX) from the phase4j folder SRC into OUT, with extra compiler flags EXTRA and, optionally, an ld64
# order file. The alignment candidates of lane R7C:
#   sh mkcand.sh . OUT/p4j-r7c-a128  -DPJM_DEC_ALIGN_BYTES=128
#   sh mkcand.sh . OUT/p4j-r7c-a128o -DPJM_DEC_ALIGN_BYTES=128 probes-r7c/dec.order
# (dec.order lists the twelve specialised decoders, lp / lc / per-run groups, lite mix fast, then strong: ld64 puts them
# first in __text, from 0x100000600.) The default candidate p4j-r7c is `CLI_NAMES=r7c sh build.sh cli` itself.
#   sh mkcand.sh SRC OUT [EXTRA] [ORDER_FILE]
H=$(cd "$(dirname "$0")/../../../.." && pwd -P)
W=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD/native-perf-20261217/bench/wrappers
P=$(cd "$1" && pwd -P); X=${3:-}; O=""
[ -n "${4:-}" ] && O="-Wl,-order_file,$(cd "$(dirname "$4")" && pwd -P)/$(basename "$4")"
cd "$P" && cc -O3 -mcpu=native -ffp-contract=off -std=c11 -Wall -Wextra -DP4J_CLI_POLICY=B4_PJM_MIX $X -I"$W" -I"$P" -I"$H/src" \
  cli.c "$P/frame.c" "$P/sort.c" "$P/inverse.c" "$P/model/pjm.c" "$H/src/algo/krans.c" "$H/src/algo/par.c" -lpthread $O -o "$2"
