#!/bin/bash
# SPDX-License-Identifier: Apache-2.0
# CLAUDE 2026-12-28 (verify:R10-frames): new file, test only. Builds and runs sctest10.c (my test of lane SC's
# b4_pack_crc() / b4_unpack_crc(), see its header) on this tree in five builds: native -O2, ASan+UBSan, TSan, -DP4J_SCALAR
# (crc.h without the CRC instruction: p4j_crc32c() = kolmo_crc32c()) and x86_64 (Rosetta; crc.h's SSE4.2 or table
# path), plus -DP4J_SELFCHECK (b4_pack() decodes every frame it writes while sc_enc is set). Modes per build:
#   api (seeds 1, 2 native; 3 elsewhere), conc (8 OS threads at once), fuzz (damaged frames of 8 inputs x policies
#   7-12 at 1 and 4 threads: b4_unpack_crc() and b4_unpack_ex() agree on verdict, output and release).
#   bash verify-r10f/sc10.sh build | run     (log: logs/sc10.log)
# CLAUDE 2026-12-28 (lane M1): COPY of claude/p4j-r10-verify-frames 6f47abeb's verify-r10f/sc10.sh (sctest10.c beside it,
# unchanged) for lane M1, run on lane M1's tree (the ScCrc as a parameter; sctest10.c's "per-thread pointers" wording
# describes p4j-r10). Changes: P is two folders up (probes-r10m1/vf/); the scratch folder is m1/sc10 (was r10vf); the
# run log goes to $2 (default probes-r10m1/logs/sc10.log); `all` builds and then runs.
#   bash probes-r10m1/vf/sc10.sh build | run | all [LOG]
set -u
H=$(cd "$(dirname "$0")" && pwd -P); P=$(cd "$H/../.." && pwd -P); ROOT=$(cd "$P/../../.." && pwd -P)
V=/Users/adnanbenali/Kolmo-Reviews/review-20261119T083610Z.J62kQD
S=/private/tmp/claude-501/s/022577916842/scratchpad/m1/sc10; B=$S/bin
mkdir -p "$B"
LOG=${2:-$P/probes-r10m1/logs/sc10.log}
q() { while ! tail -n 1 "$V/evidence/quiet-window.log" | grep -q " end "; do sleep 180; done; }
ld() { uptime | sed 's/.*load averages*: //'; }
SRC="$H/sctest10.c frame.c sort.c inverse.c model/pjm.c $ROOT/src/algo/krans.c $ROOT/src/algo/par.c"
if [ "$1" = build ] || [ "$1" = all ]; then
  q; cd "$P"; set -x
  nice -n 10 cc -O2 -mcpu=native -std=c11 -Wall -Wextra -I. -I"$ROOT/src" $SRC -lpthread -o $B/sctest10
  nice -n 10 cc -O1 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all -std=c11 -I. -I"$ROOT/src" $SRC -lpthread -o $B/sctest10-san
  nice -n 10 cc -O1 -g -fsanitize=thread -std=c11 -I. -I"$ROOT/src" $SRC -lpthread -o $B/sctest10-tsan
  nice -n 10 cc -O2 -mcpu=native -std=c11 -DP4J_SCALAR -I. -I"$ROOT/src" $SRC -lpthread -o $B/sctest10-scalar
  nice -n 10 cc -O2 -arch x86_64 -std=c11 -I. -I"$ROOT/src" $SRC -lpthread -o $B/sctest10-x86
  nice -n 10 cc -O2 -arch x86_64 -msse4.2 -std=c11 -I. -I"$ROOT/src" $SRC -lpthread -o $B/sctest10-x86sse
  nice -n 10 cc -O2 -mcpu=native -std=c11 -DP4J_SELFCHECK -I. -I"$ROOT/src" $SRC -lpthread -o $B/sctest10-selfcheck
  set +x
  [ "$1" = build ] && exit 0
fi
FILES="$V/impact/corpus/dev-small/xml__silesia-xml-1m $V/impact/corpus/dev-small/code__flac-c-128k
 $V/impact/corpus/dev/audio__esc50-1-100032 $V/formats/fonts/corpus/dev/pdf_4c38192a_hold_highway.7.ttf
 $V/impact/corpus/dev-small/csv__energy-130col-16k $V/formats/sqlite/corpus/dev/kv_small_1k.db
 $V/impact/corpus/dev/numeric__population-i64 $V/impact/corpus/dev-small/log__loghub-1m"
run1() { # LABEL CMD...
  q; local t0=$(date +%s); echo "$(date -u +%TZ) load $(ld) $1 begin"
  "${@:2}" > "$S/sc10.out" 2>&1; local rc=$?
  grep -E "^FAIL|^api|^conc|^fuzz|SCTEST10|WARNING|ERROR|runtime error" "$S/sc10.out" | head -40
  echo "$(date -u +%TZ) $1 rc=$rc $(( $(date +%s) - t0 )) s"
}
{
cd "$P"
run1 "native api 1" nice -n 10 $B/sctest10 api 1
run1 "native api 2" nice -n 10 $B/sctest10 api 2
run1 "native conc 1" nice -n 10 $B/sctest10 conc 1
run1 "native conc 2" nice -n 10 $B/sctest10 conc 2
run1 "scalar api 3" nice -n 10 $B/sctest10-scalar api 3
run1 "scalar conc 3" nice -n 10 $B/sctest10-scalar conc 3
run1 "x86 api 3" nice -n 10 $B/sctest10-x86 api 3
run1 "x86-sse4.2 api 3" nice -n 10 $B/sctest10-x86sse api 3
run1 "selfcheck api 3" nice -n 10 $B/sctest10-selfcheck api 3
run1 "asan+ubsan api 3" nice -n 10 $B/sctest10-san api 3
run1 "asan+ubsan conc 3" nice -n 10 $B/sctest10-san conc 3
run1 "tsan conc 4" env TSAN_OPTIONS=halt_on_error=0 nice -n 10 $B/sctest10-tsan conc 4
run1 "tsan api 4" env TSAN_OPTIONS=halt_on_error=0 nice -n 10 $B/sctest10-tsan api 4
s=100
for f in $FILES; do
  for p in 7 8 9 10 11 12; do
    for t in 1 4; do
      run1 "asan+ubsan fuzz $(basename $f) p$p t$t" nice -n 10 $B/sctest10-san fuzz "$f" $p $t 60 $s; s=$((s+1))
    done
  done
done
echo "SC10 DONE $(date -u +%FT%TZ)"
} > "$LOG" 2>&1
grep -c ' rc=0 ' "$LOG"; grep ' rc=' "$LOG" | grep -v ' rc=0 ' && exit 1
grep -q 'SC10 DONE' "$LOG" || exit 1
exit 0
