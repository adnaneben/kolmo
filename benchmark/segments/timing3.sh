#!/bin/bash
# #117 on #138 (the `e` tier): two timing jobs for the quiet window. Run only through tools/timed.sh.
#   timing3.sh nobit   (a) bit off against main: no slowdown. Alternating rounds main, branch, main again (a copy: the
#                      A/A pair gives the noise floor), branch, on a small set at -8, -9, -U; encode and decode.
#   timing3.sh biton   (b) bit on (-Ne) against bit off (-N): mozilla, samba, mix2g.tar (merged) and files the merge
#                      leaves alone; -T 1, -T 4, -T 10; encode, decode and peak RSS.
# Columns: job, file, binary, setting, op, threads, round, wall s, peak RSS bytes, frame bytes, load before, load after.
# Load guard: each row waits for a 1-minute load <= 12 and is retried (up to 6 times) when the load before or after it
# is above 12; rows already within the limit in the output are skipped (resumable).
# Binaries (bin/): kolmo-main = main (3a28ff70 for nobit/nobit2, d9d9ebc3 from nobit3 on), kolmo-main-aa = a copy, kolmo-e = this branch
# at 28de541a. nobit2 / biton2: the same jobs with kolmo-e2 (7f0c2cbd). nobit3 / biton3: kolmo-e3, the head with the
# minimum-gain rule on #140's final bigmem. Every frame is decoded by the binary that wrote it (before nobit3, all
# decodes used kolmo-main, so the decode rows of nobit2 and biton2 do not count). bin/REVS records each binary's commit.
V=$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD; D=$V/review40b/work/item5; B=$D/bin; tmp=$D/tmp; mkdir -p $tmp
job=$1; out=$D/timing3-$job.tsv
E=kolmo-e; case $job in *2) E=kolmo-e2; job=${job%2}; out=$D/timing3-${job}2.tsv;; *3) E=kolmo-e3; job=${job%3}; out=$D/timing3-${job}3.tsv;; esac
load() { sysctl -n vm.loadavg | awk '{print $2}'; }
waitload() { local i=0; while awk "BEGIN{exit !($(load) > 12)}" && [ $i -lt 240 ]; do sleep 15; i=$((i+1)); done; }
have() { [ -f $out ] && awk -F'\t' -v k="$1" '($2"|"$3"|"$4"|"$5"|"$6"|"$7)==k && $11<=12 && $12<=12' $out | wc -l | tr -d ' ' || echo 0; }
row() {   # file bin setting op threads round frame-bytes load-before
  printf "%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n" $job "$1" "$2" "$3" "$4" "$5" "$6" "$(awk '/real/{print $1}' $tmp/t3.err)" \
    "$(awk '/maximum resident/{print $1}' $tmp/t3.err)" "$7" "$8" "$(load)" >> $out
}
one() {   # file bin setting threads round: encode then decode, each within the load limit
  local f=$1 b=$2 s=$3 t=$4 r=$5 fr=$tmp/t3.frame
  for op in enc dec; do
    [ "$(have "$(basename $f)|$b|$s|$op|$t|$r")" -ge 1 ] && continue
    for try in 1 2 3 4 5 6; do
      $B/$b $s -T $t -f -c $V/$f > $fr 2>/dev/null                      # the frame (untimed; frames do not depend on -T)
      waitload; local l0=$(load)
      if [ $op = enc ]; then /usr/bin/time -l $B/$b $s -T $t -f -c $V/$f > /dev/null 2> $tmp/t3.err
      else /usr/bin/time -l $B/$b -d -T $t -c $fr > /dev/null 2> $tmp/t3.err; fi   # decoded by the binary that wrote it
      row "$(basename $f)" $b "$s" $op $t $r $(stat -f%z $fr) $l0
      tail -1 $out | awk -F'\t' '{exit !($11<=12 && $12<=12)}' && break
    done
  done
}
case $job in
  nobit)
    for f in corpus/dickens corpus/ooffice corpus-holdout/samba corpus/xml; do
      for s in -8 -9 -U; do for t in 1 10; do
        for r in 1 2; do one $f kolmo-main $s $t $r; one $f $E $s $t $r; one $f kolmo-main-aa $s $t $r; one $f $E $s $t $((r + 2)); done
      done; done
    done;;
  biton)   # under an hour from biton3 on: taken files at T1/T4/T10, untaken ones and mix2g.tar at the ends only
    for f in corpus-holdout/mozilla corpus-holdout/samba mkt/data/silesia.tar corpus/dickens corpus/ooffice review40b/work/exec-R06R07/data/mix2g.tar; do
      levels="8 9"; threads="1 4 10"; rounds="1 2"
      case $f in *mix2g*) levels=9; threads=10; rounds=1;; *silesia*|*dickens*|*ooffice*) threads="1 10";; esac
      for L in $levels; do for t in $threads; do
        for r in $rounds; do one $f $E -$L $t $r; one $f $E -${L}e $t $r; done
      done; done
    done;;
  *) echo "usage: $0 nobit|biton|nobit2|biton2|nobit3|biton3" >&2; exit 2;;
esac
