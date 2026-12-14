#!/bin/sh
set -eu
D=research/phase4/gif
out=${1:?existing evidence directory}
python3 "$D"/screen.py all --threads 4 10 --manifest "$D"/validation-inputs.csv --out "$out"/threads-validation.csv
python3 "$D"/screen.py all --threads 4 10 --files new.gif orangebox.gif bouncing-ball.gif stereo.gif loading.gif loading-slow.gif movicon.gif earth.gif marguerite.gif mozilla/loading.gif mozilla/anim.gif mozilla/gear1.gif mozilla/bongo.gif logo.giflib.gif test_display_labels_and_colors.giflib.gif Cspeed.giflib.gif astronaut.sips.gif logo.interlaced.gif lzw-route.gif --out "$out"/threads-panel.csv
