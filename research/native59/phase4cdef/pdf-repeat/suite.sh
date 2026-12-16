#!/bin/sh
# From the worktree root, via research/native59/devguard/devguard.py (was guard.py before 2026-12-16). Compile and verify one variant at a time.
set -eu
c=research/native59/phase4cdef/pdf-repeat
w=build/pdf-repeat
for ways in 1 2; do
    sh "$c/build.sh" "$1" "$w/test" -DREPEAT_WAYS="$ways"
    python3 -B "$c/replay.py" "$w/test" > "$w/ways$ways.csv"
    sh "$c/build.sh" "$1" "$w/instrumented" -DREPEAT_WAYS="$ways" -O1 \
        -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all
    python3 -B "$c/replay.py" "$w/instrumented" > "$w/san$ways.csv"
    cmp "$w/ways$ways.csv" "$w/san$ways.csv"
    echo "ways=$ways clean and ASan+UBSan identical"
done
