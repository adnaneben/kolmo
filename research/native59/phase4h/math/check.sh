#!/bin/sh
# Use the project guard. Generated fit rows only.
set -eu
root=$(dirname "$0")
d=$(mktemp -d /tmp/kolmo-4h-math.XXXXXXXX)
trap 'rm -rf "$d"' EXIT
sh "$root/../c/build.sh" "$d"
${CC:-cc} ${CFLAGS:--O3} -std=c11 -Wall -Wextra -Werror "$root/rates.c" "$d/c.a" -lm -o "$d/rates"
python3 -B "$root/run.py" "$d/rates" > "$d/fit.csv"
cmp "$root/fit.csv" "$d/fit.csv"
