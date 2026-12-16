#!/bin/sh
# SPDX-License-Identifier: Apache-2.0
# Run only through the external shared guard, from the repository root.
set -eu
p=research/native59/phase4i/checks/d
if [ "$#" = 0 ]; then exec python3 -B "$p/review.py" "$p"; fi
test "$#" = 4 && test "$1" = --regenerate || exit 2
stock=$2 tmp=$3 dest=$4
test ! -e "$tmp" && test ! -e "$dest" || exit 2
mkdir "$dest"
python3 -B "$p/build.py" "$stock" "$tmp" "$dest"
python3 -B "$p/probe.py" plan "$dest"
cmp "$dest/plan.jsonl" "$p/plan.jsonl"
python3 -B "$p/leaf.py" "$tmp" "$dest"
python3 -B "$p/probe.py" "$stock" "$tmp" "$dest" 0 117
python3 -B "$p/review.py" "$dest" "$dest/projection"
cmp "$dest/leaf.jsonl" "$p/leaf.jsonl"
cmp "$dest/projection/summary.csv" "$p/summary.csv"
