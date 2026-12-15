#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Must enter via the guard. Verification never schedules anything.
set -eu
p=research/native59/phase4h
if [ "$#" -eq 0 ]; then exec python3 -B "$p/verify.py"; fi
if [ "$#" != 1 ] || [ "$1" != --regenerate ]; then exit 2; fi
unset PYTHONOPTIMIZE PYTHONPATH CFLAGS CC JFLAGS SKIP_J H4_SELECT
export LC_ALL=C
python3 -B "$p/verify.py"
d=$(mktemp -d /tmp/kolmo4h-replay.XXXXXXXX)
echo "Fresh development trace $d"
a="$d/stock"
mkdir "$d/withj" "$d/j2"
sh "$p/a/build.sh" "$a"
for task in inventory 'probes bounds' 'probes rebuild' limits verify; do
    set -- $task
    name=$1
    shift
    python3 -B "$p/a/$name.py" "$a" "$@"
done
sh "$p/d/controls.sh" "$d"
SKIP_J=1 sh "$p/native.sh" "$d"
JFLAGS=-DPREFIX_ONLY sh "$p/native.sh" "$d/withj"
sh "$p/native.sh" "$d/j2"
ln -s "$d/j2" "$a/native"
python3 -B "$p/overlay.py" "$a"
python3 -B "$p/control_panel.py" "$d" "$a" fit
python3 -B "$p/direct.py" "$d" bcde fit
python3 -B "$p/direct.py" "$d/withj" j fit
python3 -B "$p/direct.py" "$d/j2" j fit
python3 -B "$p/system.py" "$d" "$a" fit
python3 -B "$p/control_panel.py" "$d" "$a" transfer
python3 -B "$p/system.py" "$d" "$a" transfer
python3 -B "$p/direct.py" "$d/j2" bcdej transfer
set -- $(PYTHONPATH="$p" python3 -B -c 'import panel; print(*panel.fit,*panel.transfer)')
test "$#" -eq 32
python3 -B "$p/control_panel.py" "$d" "$a" coverage "$@"
python3 -B "$p/system.py" "$d" "$a" coverage "$@"
python3 -B "$p/after/test.py" "$a" > "$d/after.jsonl"
python3 -B "$p/limits.py" "$d" "$a" > "$d/limits.jsonl"
cc -std=c11 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined \
    -fno-sanitize-recover=all "$p/j/check.c" -o "$d/jcheck"
ASAN_OPTIONS=detect_leaks=0 "$d/jcheck" > "$d/j.log"
cmp "$p/j/expected.txt" "$d/j.log"
python3 -B "$p/collect.py" "$d/review" "$d" "$a"
python3 -B "$p/nested.py" "$d" "$a" > "$d/review/nested.jsonl"
cp "$d/after.jsonl" "$d/limits.jsonl" "$d/review/"
python3 -B "$p/report.py" "$d/review"
python3 -B "$p/verify.py" "$d/review"
mkdir "$d/path"
python3 -B "$p/path/paths.py" build "$d/path" "$a"
for group in small typed split large merge; do
    python3 -B "$p/path/paths.py" "$group" "$d/path" "$d"
done
cmp "$d/path/paths.jsonl" "$p/path/paths.jsonl"
echo "Main development comparison complete. See EXPERIMENTS.md for the independent lane studies."
