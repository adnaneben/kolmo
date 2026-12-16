#!/bin/sh
# Invoke with python3 -B research/native59/devguard/devguard.py sh ... (was phase4cdef/guard.py before 2026-12-16)
set -eu
p=research/native59/phase4g/pdf
w=${1:?absolute fresh scratch path required}
mkdir -p "$w"
export TMPDIR="$w"
python3 -B "$p/background.py" sh "$p/build.sh" "$w"
for name in anchors threads layouts public settings repeats caps declines proof; do
    python3 -B "$p/suite.py" "$w" "$name"
done
python3 -B "$p/background.py" sh "$p/sanitize.sh" "$w"
python3 -B "$p/check.py" "$w"
for reference in "$p"/evidence/*.csv; do
    cmp "$reference" "$w/${reference##*/}"
done
