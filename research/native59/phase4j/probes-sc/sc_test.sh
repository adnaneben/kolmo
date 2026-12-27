#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-27 (lane SC): new file. Builds and runs lane SC's CRC identity test (sc_crc_test.c) on this tree:
#   native  -O3 -mcpu=native, with the encoder self-check (-DP4J_SELFCHECK: every b4_pack() frame is decoded at once,
#           which also runs sc_verify() with sc_dec NULL while sc_enc is set): gen (3 seeds), big, files (the panel,
#           policies 7-12, threads 1 and 4)
#   scalar  the same with -DP4J_SCALAR (crc.h without the CRC instruction): gen, big
#   san     -O1 ASan+UBSan: gen (1 seed), big
#   tsan    -O1 TSan: big (3 and 5 threads: pack_j()'s CRC thread runs beside the blocks and sc_word() reads its raw)
#   sh probes-sc/sc_test.sh OUTDIR [native|scalar|san|tsan ...]      (default all four)
# Every step runs under nice 10 and refuses while an official timing runs. Logs in OUTDIR; "SCCRC PASS" lines.
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
here=$(cd "$(dirname "$0")/.." && pwd -P); root=$(cd "$here/../../.." && pwd -P)
out=$1; shift
mkdir -p "$out"
tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running" >&2; exit 3; }
SRC="$here/probes-sc/sc_crc_test.c $here/frame.c $here/sort.c $here/inverse.c $here/model/pjm.c $root/src/algo/krans.c $root/src/algo/par.c"
INC="-I$here -I$root/src"
STD="-std=c11 -Wall -Wextra -Werror"
FILES=$(awk -F'\t' '{print $4}' "$V/levels-speed-20261216/files.tsv")
rc=0
for v in ${*:-native scalar san tsan}; do
  case $v in
    native) F="-O3 -mcpu=native -ffp-contract=off -DP4J_SELFCHECK" ;;
    scalar) F="-O3 -mcpu=native -ffp-contract=off -DP4J_SELFCHECK -DP4J_SCALAR" ;;
    san)    F="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all" ;;
    tsan)   F="-O1 -g -fsanitize=thread" ;;
  esac
  # shellcheck disable=SC2086
  nice -n 10 cc $STD $F $INC $SRC -lpthread -o "$out/sc_crc_$v" > "$out/build-$v.log" 2>&1 || { echo "build $v failed"; rc=1; continue; }
  case $v in
    native) runs="gen:1 gen:2 gen:3 big files" ;;
    scalar) runs="gen:4 big" ;;
    san)    runs="gen:5 big" ;;
    tsan)   runs="big" ;;
  esac
  for r in $runs; do
    m=${r%%:*}; s=${r#*:}; [ "$s" = "$r" ] && s=""
    if [ "$m" = files ]; then
      # shellcheck disable=SC2086
      SC_POLICIES="7 8 9 10 11 12" SC_THREADS="1 4" nice -n 10 "$out/sc_crc_$v" files $FILES > "$out/$v-$m.log" 2>&1
    else
      nice -n 10 "$out/sc_crc_$v" $m $s > "$out/$v-$m$s.log" 2>&1
    fi
    e=$?; [ $e = 0 ] || rc=1
    echo "$v $m$s rc=$e: $(tail -n 1 "$out/$v-$m$s.log" 2>/dev/null || tail -n 1 "$out/$v-$m.log")"
  done
done
exit $rc
