#!/bin/bash
# claude/klzma-bigmem against main 1efd7097: encode and decode must not be slower (frames are identical). Mapping and
# unmapping a large buffer costs page faults, so the set covers small inputs (single small blocks), many-block inputs
# (enwik8 and silesia.tar at the fast levels) and large blocks (-8/-9 on mozilla, samba, silesia.tar).
# Run only through tools/timed.sh. Rounds alternate main, branch, main again (a copy: the A/A pair gives the noise
# floor), branch. Each row waits for a 1-minute load <= 12 and is retried (up to 6 times) when the load before or
# after it is above 12; rows already within the limit are skipped (resumable).
# Columns: file, binary, level, op, threads, round, wall s, peak RSS bytes, frame bytes, load before, load after.
# Binaries (bin/): kolmo-main = main, kolmo-main-aa = a copy of it, kolmo-bigmem = this branch (commits in bin/REVS).
# usage: timing.sh [short]   (short: silesia.tar -8 T1/T4/T10 and mozilla -9 T1 only)
V=$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD; D=$V/review40b/work/item5; B=$D/bin; tmp=$D/tmp; mkdir -p $tmp
out=$D/timing-bigmem.tsv; [ "$1" = short ] && out=$D/timing-bigmem-short.tsv
load() { sysctl -n vm.loadavg | awk '{print $2}'; }
waitload() { local i=0; while awk "BEGIN{exit !($(load) > 12)}" && [ $i -lt 240 ]; do sleep 15; i=$((i+1)); done; }
have() { [ -f $out ] && awk -F'\t' -v k="$1" '($1"|"$2"|"$3"|"$4"|"$5"|"$6)==k && $10<=12 && $11<=12' $out | wc -l | tr -d ' ' || echo 0; }
one() {   # path bin level threads round
  local f=$1 b=$2 L=$3 t=$4 r=$5 fr=$tmp/tb.frame name=$(basename $1)
  for op in enc dec; do
    [ "$(have "$name|$b|$L|$op|$t|$r")" -ge 1 ] && continue
    for try in 1 2 3 4 5 6; do
      $B/$b $L -T $t -f -c $f > $fr 2>/dev/null
      waitload; local l0=$(load)
      if [ $op = enc ]; then /usr/bin/time -l $B/$b $L -T $t -f -c $f > /dev/null 2> $tmp/tb.err
      else /usr/bin/time -l $B/$b -d -T $t -c $fr > /dev/null 2> $tmp/tb.err; fi
      printf "%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n" $name $b $L $op $t $r "$(awk '/real/{print $1}' $tmp/tb.err)" \
        "$(awk '/maximum resident/{print $1}' $tmp/tb.err)" $(stat -f%z $fr) $l0 "$(load)" >> $out
      tail -1 $out | awk -F'\t' '{exit !($10<=12 && $11<=12)}' && break
    done
  done
}
rounds() { for r in 1 2; do one $1 kolmo-main $2 $3 $r; one $1 kolmo-bigmem $2 $3 $r; one $1 kolmo-main-aa $2 $3 $r; one $1 kolmo-bigmem $2 $3 $((r + 2)); done; }
if [ "$1" = short ]; then   # re-timing after verdict s40: silesia.tar -8 at T1/T4/T10, and mozilla -9 T1 as the control
  for t in 1 4 10; do rounds $V/mkt/data/silesia.tar -8 $t; done
  rounds $V/corpus-holdout/mozilla -9 1
  exit 0
fi
# small inputs (one block each): every level
for f in $D/bigmem-small/*; do for L in -1 -3 -6 -7 -8 -9 -U; do for t in 1 10; do rounds $f $L $t; done; done; done
# many blocks: enwik8 and silesia.tar at the fast and middle levels
for f in $V/mkt/data/enwik8 $V/mkt/data/silesia.tar; do for L in -1 -3 -6 -7; do for t in 1 10; do rounds $f $L $t; done; done; done
# large blocks: -8 and -9
for f in $V/corpus-holdout/mozilla $V/corpus-holdout/samba $V/mkt/data/silesia.tar; do for L in -8 -9; do for t in 1 4 10; do rounds $f $L $t; done; done; done
