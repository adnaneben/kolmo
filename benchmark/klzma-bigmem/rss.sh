#!/bin/bash
# Peak RSS of main and of this branch (KLZMA's match finder and the scratch buffers mapped through bigmem.h), every
# level and ultra, -T 1, -T 4 and -T 10, on mozilla, samba and silesia.tar; the frames of both are compared by SHA-256.
# Memory only (no timing claims): one run at a time under nice -n 15.
# usage: rss.sh MAIN_KOLMO BRANCH_KOLMO OUT.tsv
# Columns: file, level, threads, main peak MiB, branch peak MiB, frames identical (yes/no).
V=$HOME/Kolmo-Reviews/review-20261119T083610Z.J62kQD; main=$1; br=$2; out=$3; tmp=$(mktemp -d)
peak() {   # binary level threads file -> "peakMiB sha"
  /usr/bin/time -l nice -n 15 $1 $2 -T $3 -c $4 2> $tmp/$$.$BASHPID.err | shasum -a 256 | cut -c1-16 > $tmp/$$.$BASHPID.sha
  echo "$(awk '/maximum resident/{printf "%.0f", $1/1048576}' $tmp/$$.$BASHPID.err) $(cat $tmp/$$.$BASHPID.sha)"
}
for f in corpus-holdout/mozilla corpus-holdout/samba mkt/data/silesia.tar; do
  for L in -1 -2 -3 -4 -5 -6 -7 -8 -9 -U; do
    for T in 1 4 10; do
      a=$(peak $main $L $T $V/$f); b=$(peak $br $L $T $V/$f)
      set -- $a; am=$1; as=$2; set -- $b; bm=$1; bs=$2
      printf "%s\t%s\t%s\t%s\t%s\t%s\n" $(basename $f) $L $T $am $bm $([ "$as" = "$bs" ] && echo yes || echo no) >> $out
    done
  done
done
rm -rf $tmp
