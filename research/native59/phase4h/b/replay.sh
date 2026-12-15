#!/bin/sh
# Apache-2.0. From repository root. The caller must apply the project guard.
set -eu
p=research/native59/phase4h/b
d=$1
case "$d" in /*) test -d "$d";; *) exit 2;; esac
export LC_ALL=C
cc=${CC:-cc}
sh "$p/build.sh" "$d"
"$cc" -O3 -Wall -Wextra -Werror -std=c11 "$p/check.c" -o "$d/check"
"$cc" -O1 -g -Wall -Wextra -Werror -std=c11 -fno-omit-frame-pointer \
  -fsanitize=address,undefined -fno-sanitize-recover=all "$p/check.c" -o "$d/check-san"
for x in check check-san; do
    {
        "$d/$x"
        for n in 4194303 4194304 4194305; do "$d/$x" "$n"; done
    } > "$d/$x.txt"
    cmp "$p/checks.txt" "$d/$x.txt"
done
for src in sort study; do
    "$cc" -O3 -Wall -Wextra -Werror -std=c11 -fPIC -c "$p/$src.c" -o "$d/$src.o"
done
"$cc" -shared "$d/sort.o" "$d/study.o" -lm -o "$d/study.so"
for kind in trial split; do
    python3 -B "$p/study.py" "$d" "$kind" > "$d/$kind.csv"
    cmp "$p/$kind.csv" "$d/$kind.csv"
done
"$cc" -O3 -Wall -Wextra -Werror -std=c11 -fPIC -shared "$p/rotate.c" -o "$d/rotate.so"
python3 -B "$p/rotate.py" "$d/rotate.so" > "$d/rotate.csv"
cmp "$p/rotate.csv" "$d/rotate.csv"
{
    echo 'n,z,raw_sha256,payload_sha256,restored_sha256'
    python3 -B "$p/edges.py" "$d/study.so" 262143 262144 262145 4194303 4194304 4194305
} > "$d/edges.csv"
cmp "$p/edges.csv" "$d/edges.csv"
echo "B development verification passed"
