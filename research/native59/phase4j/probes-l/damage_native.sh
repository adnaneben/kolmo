#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-18 (lane L): new file, not Codex code. Measurement script of lane L (lanes/L.md).
# lane L: the damage test in a native -O2 build (build.sh builds it under ASan+UBSan only), every policy 7..12
W=${W:-$(cd "$(dirname "$0")/../../../.." && pwd)}  # repository root
H=$W/research/native59/phase4j
C=${REVIEW:?set REVIEW to the review folder}
cd $H || exit 1
cc -std=c11 -Wall -Wextra -Werror -O2 -I$H -I$W/src -I$W/tests/independence -DP4J_SELFCHECK damage_test.c $H/frame.c $H/sort.c $H/inverse.c $H/model/pjm.c $W/src/algo/krans.c $W/src/algo/par.c -lpthread -o $W/build/l/damage_native || exit 1
for p in 7 8 9 10 11 12; do
  nice -n 10 $W/build/l/damage_native -p $p -n 200 $C/impact/corpus/dev-small/xml__silesia-xml-1m $C/impact/corpus/dev/audio__esc50-1-100032 $C/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf || { echo FAIL p$p; exit 1; }
done
echo damage_native ALL OK
