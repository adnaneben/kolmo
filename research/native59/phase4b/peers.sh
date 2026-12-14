#!/bin/sh
# Correctness only. Use a fresh artifact directory outside the checkout.
set -eu
cd "$(dirname "$0")"
d=../../../build/p4b
raw=../../../tests/v12/r0.0.2/in/mixed.bin
pins=$PWD/evidence/preflight.sha
sh build.sh worker cell.c
case "$1" in
    produce)
        python3 verify.py
        sh build.sh suite frame_test.c
        "$d/suite" > "$d/portable.csv"
        # Exclude only the two large, Linux-only stress rows.
        sed '/^zero:16777217,/,$d' evidence/final-threads.csv | cmp - "$d/portable.csv"
        mkdir "$2"
        for p in 0 1 2 3 4 5; do
            "$d/worker" prep enc "$p" 1 "$raw" "$2/$p"
        done
        (cd "$2" && shasum -a 256 -c "$pins")
        ;;
    consume)
        shift
        [ "$#" -gt 0 ] || exit 1
        for peer do
            echo "Checking $peer"
            (cd "$peer" && shasum -a 256 -c "$pins")
            for p in 0 1 2 3 4 5; do
                "$d/worker" check dec "$p" 4 "$raw" "$peer/$p"
                "$d/worker" check enc "$p" 4 "$raw" "$peer/$p"
            done
        done
        ;;
    *) exit 2 ;;
esac
