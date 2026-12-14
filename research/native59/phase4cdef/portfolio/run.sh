#!/bin/sh
set -eu
cd "$(dirname "$0")"
root=${1:-../../../..}
out=$(mktemp -d ./trial.XXXXXXXX)
echo "$out"
guard="$root/research/native59/phase4cdef/guard.py"
python3 -B "$guard" nice -n 19 sh build.sh "$root" "$out"
python3 -B "$guard" nice -n 19 python3 -B replay.py "$root" "$out"
python3 -B "$guard" nice -n 19 sh failure.sh "$root" "$out"
