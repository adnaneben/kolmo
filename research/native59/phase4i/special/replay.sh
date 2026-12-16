#!/bin/sh
# Run under the shared guard from the checkout root. Fresh absolute scratch.
set -eu
p=research/native59/phase4i/special
w=${1:?fresh absolute scratch}
case "$w" in /*) ;; *) exit 2 ;; esac
test -d "$w" && test -z "$(ls -A "$w")" || exit 2
export TMPDIR="$w"
python3 -B research/native59/phase4h/a/build.py "$w" library M
sh "$p/build.sh" "$w/M" "$w"
for name in exact flush reverse adler array suffix
do
    python3 -B "$p/verify.py" "$w" "$name" ample
    case "$name" in
        exact|flush)
            for job in floor below edge above workers
            do
                python3 -B "$p/verify.py" "$w" "$name" "$job"
            done ;;
    esac
done
python3 -B "$p/verify.py" "$w" flush fault
python3 -B "$p/verify.py" "$w" collect
python3 -B "$p/check.py" "$w"
cmp "$w/inputs.csv" "$p/evidence/inputs.csv"
cmp "$w/frames.csv" "$p/evidence/frames.csv"
