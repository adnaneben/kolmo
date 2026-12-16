#!/bin/sh
set -eu
# Since 2026-12-16 this runs under the shared slot-and-log guard (devguard, finding B155-1);
# evidence committed before then was produced under phase4cdef/guard.py, which took no slot.
cd "$(dirname "$0")"
root=${1:-../../../..}
out=$(mktemp -d ./trial.XXXXXXXX)
echo "$out"
guard=$(pwd -P)/../../devguard/devguard.py
python3 -B "$guard" nice -n 19 sh build.sh "$root" "$out"
python3 -B "$guard" nice -n 19 python3 -B replay.py "$root" "$out"
python3 -B "$guard" nice -n 19 sh failure.sh "$root" "$out"
