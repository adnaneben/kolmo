#!/bin/sh
set -eu
cd "$(dirname "$0")"
repo=${1:-../../../../..}
d=tests/independence
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
git -C "$repo" archive a17e897820d26f779a4a292ae178a443b9196d21 "$d/inputs.c" "$d/indep.h" "$d/vectors/v1.txt" > "$tmp/in.tar"
tar -xf "$tmp/in.tar" -C "$tmp"
h="$tmp/$d"
./build.sh "$tmp/compare" -I"$h" compare.c "$h/inputs.c"
# Recompute codec 18 minima from frozen vectors and require all five cells.
awk 'FNR==NR && $1=="c18" {split($3,s,"="); split($4,r,"="); rc[$2,s[2]]=r[2]; next}
     FNR==NR || FNR==1 {next}
     { min=$3; for(i=0;i<5;i++){if(!(($1,i) in rc) || rc[$1,i]!=$(4+i))exit 1;
       if(rc[$1,i]>0 && rc[$1,i]<min)min=rc[$1,i]}
       if(min!=$9)exit 1; print $1,$2,$3,min,$29 }' "$h/vectors/v1.txt" ../compare/extended.tsv > "$tmp/cases"
"$tmp/compare" < "$tmp/cases" > "$tmp/results"
cat "$tmp/results"
