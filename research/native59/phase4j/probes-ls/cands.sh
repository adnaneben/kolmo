#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane LS): new file, not Codex code. Builds the step-0 candidate arms (timing switches on lspatch.py's
# probe copy of the base sort.c; plan/ROUND10.md lane LS, candidates (a)-(c)) and checks each against the base sorter with
# vab_ls (column, rows, counted run heads) before it is timed.
#   (a) byte level H_DIST / H_PW: d96, d128, d192, d256 (H_PW 32), d128p64, d256p64 (H_PW 64); integer levels pinned
#       at the base's 64 / 32 (LS_DW, LS_PWW)
#   (b) h1b: lane H's H1b in the last byte-level induction (LS_H1B=1)
#   (c) integer levels: w32, w128, w192 (LS_DW), w128p64 (LS_DW 128, LS_PWW 64); na = IL-a off (IL_AMAX=0: the integer
#       levels' separate cursor array and naming loop, Codex's layout) and x = IK's exact free-cursor ceiling on that path
#   comb = the best of each family in the first (loaded) round, together: h1b + d256p64 (w*: no gain; added 2026-12-27)
#   cands.sh build | check FILE... | one NAME   (one: build a single arm)
set -eu
cd "$(dirname "$0")/.."
B=../../../build/p4j/ls
ARMS="d96:-DH_DIST=96 -DLS_DW=64 -DLS_PWW=32
d128:-DH_DIST=128 -DLS_DW=64 -DLS_PWW=32
d192:-DH_DIST=192 -DLS_DW=64 -DLS_PWW=32
d256:-DH_DIST=256 -DLS_DW=64 -DLS_PWW=32
d128p64:-DH_DIST=128 -DH_PW=64 -DLS_DW=64 -DLS_PWW=32
d256p64:-DH_DIST=256 -DH_PW=64 -DLS_DW=64 -DLS_PWW=32
h1b:-DLS_H1B=1
w32:-DLS_DW=32
w128:-DLS_DW=128
w192:-DLS_DW=192
w128p64:-DLS_DW=128 -DLS_PWW=64
comb:-DLS_H1B=1 -DH_DIST=256 -DH_PW=64 -DLS_DW=64 -DLS_PWW=32"
case $1 in
  build)
    IFS=$'\n'
    for a in $ARMS; do nm=${a%%:*}; fl=${a#*:}
      IFS=' ' sh probes-ls/build.sh stagep "$nm" "$fl"
      IFS=' ' sh probes-ls/build.sh vabls "$nm" "$fl"
    done
    sh probes-ls/build.sh stagex ;;
  one) IFS=$'\n'
    for a in $ARMS; do nm=${a%%:*}; fl=${a#*:}; [ "$nm" = "$2" ] || continue
      IFS=' ' sh probes-ls/build.sh stagep "$nm" "$fl"; IFS=' ' sh probes-ls/build.sh vabls "$nm" "$fl"
    done ;;
  check) shift
    IFS=$'\n'
    for a in $ARMS; do nm=${a%%:*}
      probes-ls/ok.sh >/dev/null || { echo "ok.sh refused"; exit 1; }
      echo "== $nm"; IFS=' ' nice -n 10 "$B/vabls_$nm" 1 "$@" | tail -n 1
    done ;;
esac
