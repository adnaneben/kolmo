#!/bin/sh
set -eu
D=research/phase4/gif
out=${1:?existing evidence directory}
python3 "$D"/screen.py plain stock all --caps 512 1024 --files motion-control.gif labels.interlaced.gif --out "$out"/caps-routed.csv
python3 "$D"/screen.py motion --threads 4 10 --files mozilla/bongo.gif loading-slow.gif motion-control.gif --out "$out"/threads-motion.csv
python3 "$D"/screen.py seq display palette --threads 4 10 --files logo.interlaced.gif --out "$out"/threads-still.csv
