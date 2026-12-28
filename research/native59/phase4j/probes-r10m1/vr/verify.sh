#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# verify:R10-review's tests (CLAUDE 2026-12-27 (verify:R10-review), new file, test only, not Codex code). Round 10
# changed one codec thing, lane SC (frame.c sc_word / sc_verify / b4_pack_crc / b4_unpack_crc, cli.c adapters,
# kwrap_p4j.h running CRC); LC and LS changed no codec file. These targets attack SC:
#   crcbr   kwrap_p4j.h kw_crc32c_more() in its three branches: arm64 hw, arm64 +nocrc (table), x86_64 -msse4.2 (hw),
#           x86_64 plain (table; Rosetta)                                                          (crcbr.c)
#   thr     the _Thread_local pointers under concurrent application threads, wrappers and plain calls mixed, the CRC
#           thread of pack_j() included: TSan and ASan+UBSan builds of this tree's frame          (thr.c)
#   ffz     (ffzts: built with -DP4J_TEST_SCALE) frame-level differential fuzz, this tree (b4_unpack_crc) against the base (b4_unpack_ex), ASan+UBSan, the
#           two outputs diffed line for line                                                       (ffz.c)
#   kwfz    container-level differential fuzz of the shell, cli.c of both trees built with ASan+UBSan in three
#           variants: seg (KW_SEG_MAX 150,000: many segments), decline (seg + kw_cap() = n/2 + 64: incompressible
#           segments declined, z = 0), full (KW_SEG_MAX as shipped; inputs above 1 MiB, the release path) (kwfz.py)
#   tls     does the first access to a _Thread_local variable allocate on this OS? (doc check of "no new allocation")
#   sh verify.sh BASE_TREE OUT [crcbr thr ffz ffzts kwfz tls]
# BASE_TREE: `git archive claude/p4j-r9 research/native59/phase4j | tar -x -C BASE_TREE` (the phase4j sources only;
# src/ comes from this worktree, unchanged between r9 and r10). Every build and run under nice 10; refuses while an
# official timing runs (quiet-window.log) or while a final-session.lock or *-wants-4T exists.
# CLAUDE 2026-12-28 (lane M1): COPY of claude/p4j-r10-review e95ad10e's verify-r10-review/verify.sh (with thr.c, ffz.c,
# kwfz.py, crcbr.c, tls.c and ffzsum.sh beside it, unchanged) for lane M1, which runs it with BASE_TREE = an archive of
# claude/p4j-r10 3bd81304 (lane SC's _Thread_local pointers) and this tree (lane M1: the same state as a parameter) as
# the tree under test; in the logs and binary names "r10" means THE TREE UNDER TEST (here lane M1's), "base" p4j-r10.
# Changes: `here` is two folders up (probes-r10m1/vr/); t is this folder; FFZ_BASE_R10=1 also builds the base side of
# ffz with -DR10, so that both sides run b4_pack_crc() / b4_unpack_crc() (p4j-r10's thread-local wrappers against
# lane M1's parameter wrappers, line for line); without it the base side runs b4_pack() / b4_unpack_ex() as before.
set -u
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
LK=$V/native-perf-20261217/bench/locks
here=$(cd "$(dirname "$0")/../.." && pwd -P); root=$(cd "$here/../../.." && pwd -P); t=$here/probes-r10m1/vr
B=$(cd "$1/research/native59/phase4j" && pwd -P); OUT=$2; shift 2
mkdir -p "$OUT"
ok() {
  tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end " || { echo "official timing running: stop" >&2; exit 3; }
  [ -d "$LK/final-session.lock" ] && { echo "final-session.lock held: stop" >&2; exit 3; }
  return 0
}
SAN="-O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all"
LIBS="$root/src/algo/krans.c $root/src/algo/par.c -lpthread"
frame() { echo "$1/frame.c $1/sort.c $1/inverse.c $1/model/pjm.c"; }
rc=0
for v in ${*:-crcbr thr ffz ffzts kwfz tls}; do
  ok
  case $v in
  crcbr)
    for a in hw nocrc x86hw x86tab; do
      case $a in
        hw) F="-O2 -mcpu=native"; R="" ;; nocrc) F="-O2 -march=armv8-a+nocrc"; R="" ;;
        x86hw) F="-O2 -arch x86_64 -msse4.2"; R="arch -x86_64" ;; x86tab) F="-O2 -arch x86_64"; R="arch -x86_64" ;;
      esac
      # shellcheck disable=SC2086
      nice -n 10 cc -std=c11 -Wall -Wextra $F -I"$here" "$t/crcbr.c" -o "$OUT/crcbr-$a" 2> "$OUT/crcbr-$a.build" || { echo "crcbr $a build failed"; rc=1; continue; }
      # shellcheck disable=SC2086
      nice -n 10 $R "$OUT/crcbr-$a" > "$OUT/crcbr-$a.log" 2>&1 || rc=1
      echo "crcbr $a: $(tail -n 1 "$OUT/crcbr-$a.log")"
    done ;;
  thr)
    # frame.c compiled on its own with pthread_create renamed (thr.c counts pack_j()'s CRC threads); normal and
    # -DP4J_TEST_SCALE builds (the latter reaches the CRC thread from 1 MiB: 256 KiB blocks)
    for sc in "" ts; do
      D=""; [ "$sc" = ts ] && D="-DP4J_TEST_SCALE"
      for k in tsan san; do
        K="-O1 -g -fsanitize=thread"; [ $k = san ] && K=$SAN
        # shellcheck disable=SC2086
        nice -n 10 cc -std=c11 $K $D -Dpthread_create=thr_pthread_create -I"$here" -I"$root/src" -c "$here/frame.c" -o "$OUT/thr-frame-$k$sc.o" &&
        # shellcheck disable=SC2086
        nice -n 10 cc -std=c11 $K $D -I"$here" -I"$root/src" "$t/thr.c" "$OUT/thr-frame-$k$sc.o" "$here/sort.c" "$here/inverse.c" "$here/model/pjm.c" $LIBS -o "$OUT/thr-$k$sc" || { echo "thr $k$sc build failed"; rc=1; continue; }
        if [ $k = tsan ]; then
          TSAN_OPTIONS="halt_on_error=0 exitcode=66" nice -n 10 "$OUT/thr-$k$sc" 6 48 > "$OUT/thr-$k$sc.log" 2>&1; e=$?
        else
          ASAN_OPTIONS=detect_leaks=0 nice -n 10 "$OUT/thr-$k$sc" 8 48 > "$OUT/thr-$k$sc.log" 2>&1; e=$?
        fi
        [ $e = 0 ] || rc=1
        echo "thr $k$sc rc=$e: $(grep -c 'WARNING: ThreadSanitizer' "$OUT/thr-$k$sc.log") TSan warnings; $(tail -n 1 "$OUT/thr-$k$sc.log")"
      done
    done ;;
  ffz|ffzts)
    # ffzts: the same pair built with -DP4J_TEST_SCALE (256 KiB blocks: multi-block P4J frames from small inputs)
    D=""; [ $v = ffzts ] && D="-DP4J_TEST_SCALE"
    # shellcheck disable=SC2046,SC2086
    BR=""; [ "${FFZ_BASE_R10:-0}" = 1 ] && BR="-DR10"   # CLAUDE 2026-12-28 (lane M1)
    nice -n 10 cc -std=c11 $SAN $D $BR -I"$B" -I"$root/src" "$t/ffz.c" $(frame "$B") $LIBS -o "$OUT/ffz-base" || { echo "ffz base build failed"; rc=1; }
    # shellcheck disable=SC2046,SC2086
    nice -n 10 cc -std=c11 $SAN $D -DR10 -I"$here" -I"$root/src" "$t/ffz.c" $(frame "$here") $LIBS -o "$OUT/ffz-r10" || { echo "ffz r10 build failed"; rc=1; }
    for s in 1 2; do
      ASAN_OPTIONS=detect_leaks=0 nice -n 10 "$OUT/ffz-base" 3 ${FFZ_MUT:-30} $s > "$OUT/ffz-base-$s.log" 2>&1 &
      ASAN_OPTIONS=detect_leaks=0 nice -n 10 "$OUT/ffz-r10" 3 ${FFZ_MUT:-30} $s > "$OUT/ffz-r10-$s.log" 2>&1
      wait
      if cmp -s "$OUT/ffz-base-$s.log" "$OUT/ffz-r10-$s.log"; then r=SAME; else r=DIFF; rc=1; fi
      echo "ffz seed $s: $r; $(tail -n 1 "$OUT/ffz-r10-$s.log"); accepted decodes r10 $(grep -c ' rc=0 ' "$OUT/ffz-r10-$s.log"), of mutated $(grep '^M ' "$OUT/ffz-r10-$s.log" | grep -c ' rc=0 '); FAIL lines $(grep -c '^FAIL' "$OUT/ffz-r10-$s.log")"
    done ;;
  kwfz)
    for tr in base r10; do
      T=$here; [ $tr = base ] && T=$B
      for var in seg decline full; do
        sed -e 's|^#define KW_SEG_MAX ((size_t)B4_MAX)|#define KW_SEG_MAX ((size_t)150000)|' "$T/cli.c" > "$OUT/cli-$tr-seg.c"
        sed -e 's|^#define KW_SEG_MAX ((size_t)B4_MAX)|#define KW_SEG_MAX ((size_t)150000)|' \
            -e 's|^static size_t kw_cap(size_t n) { return b4_bound(n); }|static size_t kw_cap(size_t n) { return n / 2 + 64; }|' "$T/cli.c" > "$OUT/cli-$tr-decline.c"
        cp "$T/cli.c" "$OUT/cli-$tr-full.c"
        grep -q 'return n / 2 + 64' "$OUT/cli-$tr-decline.c" || { echo "decline sed failed ($tr)"; rc=1; }
        # shellcheck disable=SC2046,SC2086
        nice -n 10 cc -std=c11 $SAN -DP4J_CLI_POLICY=B4_PJM_MIX -I"$T" -I"$root/src" "$OUT/cli-$tr-$var.c" $(frame "$T") $LIBS -o "$OUT/kw-$tr-$var" || { echo "kw $tr $var build failed"; rc=1; }
      done
    done
    for var in seg decline full; do
      ok
      sz="0,1,1000,149999,150000,150001,300000,450001,700000"; m=${KWFZ_MUT:-110}
      [ $var = full ] && { sz="1100000,1600000,3200000"; m=${KWFZ_MUT_FULL:-60}; }
      nice -n 10 python3 -I "$t/kwfz.py" "$OUT/kwfz-$var" "$OUT/kw-base-$var" "$OUT/kw-r10-$var" "$m" 7 "$sz" > "$OUT/kwfz-$var.log" 2>&1 || rc=1
      echo "kwfz $var: $(tail -n 1 "$OUT/kwfz-$var.log")"
    done
    # the three encoder paths of kw_compress() exist in these inputs: coded (z < len), stored with a frame (z >= len,
    # the codec's CRC), declined (z = 0, the shell's chain); KW_VERBOSE counts coded / stored
    python3 -I -c "
import random,sys;r=random.Random(3);b=bytearray()
for i in range(7): b+= r.randbytes(100000) if i%2 else (b'the frame of block '*6000)[:100000]
open(sys.argv[1],'wb').write(b); open(sys.argv[2],'wb').write(r.randbytes(300001))" "$OUT/mix.bin" "$OUT/rnd.bin"
    for var in seg decline; do for f in mix rnd; do for tr in base r10; do
      KW_VERBOSE=1 ASAN_OPTIONS=detect_leaks=0 "$OUT/kw-$tr-$var" c "$OUT/$f.bin" "$OUT/$f-$tr-$var.kwb" 2>> "$OUT/paths.log"
    done
    ASAN_OPTIONS=detect_leaks=0 "$OUT/kw-r10-$var" d "$OUT/$f-r10-$var.kwb" "$OUT/$f.out" && cmp -s "$OUT/$f.bin" "$OUT/$f.out" && \
      cmp -s "$OUT/$f-base-$var.kwb" "$OUT/$f-r10-$var.kwb" && r=SAME || { r=DIFF; rc=1; }
    echo "paths $var $f: kwb $r, $(tail -n 1 "$OUT/paths.log" | sed 's/.*segments=/segments=/;s/ payload.*//')"
    done; done ;;
  tls)
    nice -n 10 cc -std=c11 -O2 "$t/tls.c" -o "$OUT/tls" && "$OUT/tls" > "$OUT/tls.log" 2>&1
    echo "tls: $(cat "$OUT/tls.log")" ;;
  esac
done
exit $rc
