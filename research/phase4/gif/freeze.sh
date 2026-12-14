#!/bin/sh
# Freeze copies of the two measured executables and a byte-identical A/A control.
# This never starts a timed run and never writes to the shared queue.
set -eu
D=research/phase4/gif
base=8e2d15029a09eebb9060f473a774c944774304c8
package=${1:?supply a new package directory}
git diff --quiet -- "$D/gif.patch" "$D/cell.sh"
git diff --cached --quiet -- "$D/gif.patch" "$D/cell.sh"
shasum -a 256 -c "$D/measured.sha256"
mkdir "$package"
cp build/base "$package/stock"
cp build/base "$package/stock-aa"
cp build/candidate "$package/candidate"
cp "$D/cell.sh" "$D/gif.patch" "$D/inputs.csv" "$D/validation-inputs.csv" "$package/"
printf '%s\n' "$base" > "$package/stock.commit"
cp "$package/stock.commit" "$package/stock-aa.commit"
printf 'base %s\npatch %s\n' "$base" "$(git rev-parse HEAD:$D/gif.patch)" > "$package/candidate.commit"
(cd "$package" && shasum -a 256 stock stock-aa candidate *.commit cell.sh gif.patch *.csv > SHA256SUMS &&
 shasum -a 256 -c SHA256SUMS)
