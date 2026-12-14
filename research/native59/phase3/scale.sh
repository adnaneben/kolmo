#!/bin/sh
set -eu
cd "$(dirname "$0")"
repo=${1:-../../../../..}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
d=tests/independence
git -C "$repo" archive a17e897820d26f779a4a292ae178a443b9196d21 "$d/inputs.c" "$d/indep.h" "$d/vectors/v1.txt" > "$tmp/in.tar"
tar -xf "$tmp/in.tar" -C "$tmp"
h="$tmp/$d"
./build.sh "$tmp/scale" -I"$h" scale.c "$h/inputs.c"
awk '$1=="input" {split($3,v,"="); split($4,t,"="); n=v[2]; hash=t[2]; min=n; sets=0; name=$2}
     $1=="c18" && n>262144 {split($3,s,"="); split($4,r,"=");
       if(name!=$2 || s[2]!=sets || (r[2]<=0 && r[2]!=-3))exit 1;
       if(r[2]>0 && r[2]<min)min=r[2]; if(++sets==5)print name,hash,n,min}' "$h/vectors/v1.txt" > "$tmp/cases"
"$tmp/scale" < "$tmp/cases" > "$tmp/results"
cat "$tmp/results"
