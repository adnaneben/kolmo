#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-26 (lane HW): probe only. One candidate of lane HW parts A/B: the command-line codec (probes-r7c/mkcand.sh,
# the bench flags) from this folder with the switches named in NAME, dec_fast's disassembly ($H/cNAME_df.s; the hot
# head loop's static counts: probes-hw/hotloop.py), and the pjlpair harnesses against the base pjm.c (pair_NAME: copy B
# = candidate; pair_NAME_rev: copy A = candidate). NAME lists switches joined by '-': part A's walk switches TB G U KP
# DOT CLAMP P1 (any of them sets PJM_HW_WALK=1; the others are set to 0) and part B's RUN LEN; "DEF..." = the defaults in pjm.c (plus EXTRA_FLAGS).
#   sh mkvar.sh NAME [EXTRA_FLAGS]
set -eu
here=$(cd "$(dirname "$0")" && pwd -P)
H=/private/tmp/claude-501/s/022577916842/scratchpad/hw
name=$1; extra=${2:-}
F=""
walk=0
case "$name" in DEF*) def=1;; *) def=0;; esac
if [ "$name" != base ] && [ $def = 0 ]; then
  for w in TB G U KP DOT CLAMP P1; do case "-$name-" in *-$w-*) F="$F -DPJM_HW_$w=1"; walk=1;; *) F="$F -DPJM_HW_$w=0";; esac; done
  for w in RUN LEN; do case "-$name-" in *-$w-*) F="$F -DPJM_HW_$w=1";; esac; done
fi
F="-DPJM_HW_WALK=$walk $F $extra"; [ $def = 1 ] && F="$extra"
[ "$name" = base ] && { echo "mkvar: name base is reserved (pjm_base.c = claude/p4j-r8)"; exit 2; }
cp "$here/../model/pjm.c" "$H/src/pjm_$name.c"
(cd "$here/.." && nice -n 10 sh probes-r7c/mkcand.sh . "$H/bin/c$name" "$F")
otool -tV "$H/bin/c$name" | awk '/^_dec_fast:/{f=1} f&&/^_[a-z]/&&!/^_dec_fast:/{exit} f' > "$H/c${name}_df.s"
echo "== $name flags:$F"
python3 "$here/hotloop.py" "$H/c${name}_df.s" | grep "in_memory=False" || true
TMPDIR=$H FB="$F" sh "$here/mkpair_hw.sh" "$H/bin/pair_$name" "$H/src/pjm_base.c" "$H/src/pjm_$name.c"
TMPDIR=$H FA="$F" sh "$here/mkpair_hw.sh" "$H/bin/pair_${name}_rev" "$H/src/pjm_$name.c" "$H/src/pjm_base.c"
