#!/bin/sh
# Untimed. Run after build.sh and staging build/inputs, from the checkout root.
set -eu
D=$PWD/research/phase4/gif
mkdir -p build/replay
(cd build && shasum -a 256 -c SHA256SUMS)
python3 "$D"/screen.py plain stock --out build/replay/base.csv
python3 "$D"/screen.py all seq display palette motion off plain_on --out build/replay/screen.csv
python3 "$D"/layout.py > build/replay/controls.csv
python3 "$D"/screen.py plain stock seq display palette motion all off plain_on \
    --manifest "$D"/validation-inputs.csv --out build/replay/validation.csv
python3 "$D"/screen.py all --threads 4 10 --files motion-control.gif labels.interlaced.gif mozilla/Anieyes.gif --out build/replay/threads.csv
python3 "$D"/screen.py plain stock all --caps 256 320 --files motion-control.gif labels.interlaced.gif --out build/replay/caps.csv
python3 "$D"/summarize.py build/replay > build/replay/summary.csv
"$D"/extra.sh build/replay
python3 "$D"/boundaries.py build/replay > build/replay/boundaries.csv
python3 "$D"/rss.py > build/replay/rss.csv
"$D"/threads.sh build/replay
python3 "$D"/verify.py build/replay
