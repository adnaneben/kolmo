#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
#
# run_gate2.sh: lane D2's step-0 measurements (go/no-go), reproducible. CLAUDE 2026-12-24 (lane D2), new file.
#
# WHAT: builds pjcyc (model alone) from the base pjm.c and from pjm.c with d2_prefetch.patch applied, with one
#       prefetch switch on per binary, and runs cycab.py (alternated arms, an A/A arm) on the 33 block-sorted strings:
#         session 1: fast, arms base, aa, a (PJM_D2_APT), b (PJM_D2_NEXT), c (PJM_D2_LEN), abc (all three)
#         session 2: fast, arms base, aa, a1 (APT with one prefetch per row: -DPJM_D2_APT1), kapt (the two children's
#                    rows at the start of the level: PJM_D2_KAPT), gs1 (grandchildren's s1c cells: PJM_D2_GS1);
#                    then lite and mix, arms base, aa, b, c
#       Results: logs/g0-fast.*, logs/g1-*.* and lanes/D2.md. The patch is NOT in the codec (no-go).
# Usage: sh run_gate2.sh WORKDIR BWTDIR     (BWTDIR: model/mkbwt.sh's 33 strings; WORKDIR: scratch)
set -eu
here=$(cd "$(dirname "$0")" && pwd)
D=$1
W=$2
B=$D/bin
mkdir -p "$B"
cp "$here/../model/pjm.c" "$D/pjm-base.c"
cp "$here/../model/pjm.c" "$D/pjm-d2.c"
(cd "$D" && patch -s pjm-d2.c < "$here/d2_prefetch.patch")
cp "$here/../model/pjm.h" "$here/../model/pjm_tables.h" "$D/"
M="sh $here/mkcyc.sh"
$M "$D/pjm-base.c" "$B/cyc-base"
$M "$D/pjm-d2.c" "$B/cyc-a" '-DPJM_D2_APT(p)=1'
$M "$D/pjm-d2.c" "$B/cyc-b" '-DPJM_D2_NEXT(p)=1'
$M "$D/pjm-d2.c" "$B/cyc-c" '-DPJM_D2_LEN(p)=1'
$M "$D/pjm-d2.c" "$B/cyc-abc" '-DPJM_D2_APT(p)=1' '-DPJM_D2_NEXT(p)=1' '-DPJM_D2_LEN(p)=1'
$M "$D/pjm-d2.c" "$B/cyc-a1" '-DPJM_D2_APT(p)=1' -DPJM_D2_APT1
$M "$D/pjm-d2.c" "$B/cyc-kapt" '-DPJM_D2_KAPT(p)=1'
$M "$D/pjm-d2.c" "$B/cyc-gs1" '-DPJM_D2_GS1(p)=1'
P="$here/cycab.py"
python3 "$P" "$D/g0-fast.tsv" fast 3 3 base="$B/cyc-base" aa="$B/cyc-base" a="$B/cyc-a" b="$B/cyc-b" c="$B/cyc-c" \
    abc="$B/cyc-abc" -- "$W"/*.b[0-9] > "$D/g0-fast.log" 2>&1
python3 "$P" "$D/g1-fast.tsv" fast 3 3 base="$B/cyc-base" aa="$B/cyc-base" a1="$B/cyc-a1" kapt="$B/cyc-kapt" \
    gs1="$B/cyc-gs1" -- "$W"/*.b[0-9] > "$D/g1-fast.log" 2>&1
for p in lite mix; do
    python3 "$P" "$D/g1-$p.tsv" $p 3 3 base="$B/cyc-base" aa="$B/cyc-base" b="$B/cyc-b" c="$B/cyc-c" -- "$W"/*.b[0-9] \
        > "$D/g1-$p.log" 2>&1
done
tail -7 "$D/g0-fast.log" "$D/g1-fast.log"
tail -5 "$D/g1-lite.log" "$D/g1-mix.log"
