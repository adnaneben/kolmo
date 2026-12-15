#!/bin/sh
# Invoke through the project's guard on Mac. No controlled measurements.
set -eu
cd "$(dirname "$0")"
d=$(mktemp -d /tmp/h4c-trial.XXXXXXXX)
trap 'rm -rf "$d"' EXIT
${CC:-cc} ${CFLAGS:--O3} -std=c11 -Wall -Wextra -Werror trial.c -o "$d/trial"
python3 -B panel.py "$d/trial" > "$d/actual.csv"
cmp "$d/actual.csv" panel.csv
