#!/bin/sh
# Darwin Mac queue. Build and check only, never time or enqueue.
set -eu
cd "$(dirname "$0")/../../.."
src=research/native59/window2
out=${1:-../native59-window2}
mkdir "$out"
bin=$out/stage_bench-native
flags='-O3 -mcpu=native -ffp-contract=off -Wall -Wextra -Werror -Isrc'
link='-Wl,-dead_strip -lpthread -lm'
units="$src/stage.c src/algo/ksa/ksa.c src/algo/kbwt/kbwt.c"
shasum -a 256 $units src/algo/ksa/ksa.h src/algo/kbwt/kbwt.h "$src"/build.sh "$src"/cell.sh > "$out/source.sha256"
{
    echo "Build HEAD (driver pinned by source.sha256)"
    git rev-parse HEAD
    echo "Last KSA/KBWT commit"
    git log -1 --format=%H -- src/algo/ksa src/algo/kbwt
    cc --version
    echo "cc $flags $units -o $bin $link"
} > "$out/build.txt"
cc $flags $units -o "$bin" $link
shasum -a 256 -c "$out/source.sha256"
cp "$bin" "$bin-aa"
digest=$(shasum -a 256 < "$bin")
sed "s/@NATIVE_SHA256@/${digest%% *}/" "$src/cell.sh" > "$out/cell.sh"
chmod 555 "$bin" "$bin-aa" "$out/cell.sh"
(
    cd "$out"
    shasum -a 256 stage_bench-native stage_bench-native-aa cell.sh source.sha256 build.txt > SHA256SUMS
    shasum -a 256 -c SHA256SUMS
)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
prefix=$tmp/banana
printf banana > "$prefix.raw"
cp "$prefix.raw" "$prefix.lzp"
printf annbaa > "$prefix.bwt"
printf 'n 6\nlz 6\nprimary 4\nhave_bwt 1\nI 4\nI 3\n' > "$prefix.meta"
for arm in native native-aa; do
    for stage in sais_fwd sais_inv; do
        "$out/cell.sh" "$arm" check "$stage" "$prefix" 1 "$prefix.raw"
    done
done
printf 'n 6\nlz 6\nprimary 3\nhave_bwt 1\nI 3\n' > "$prefix.meta"
if "$out/cell.sh" native check sais_fwd "$prefix" 1 "$prefix.raw" 2> "$tmp/error"; then
    echo 'incorrect primary accepted' >&2
    exit 1
fi
grep -q 'prepared bytes/primary differ' "$tmp/error"
echo 'Untimed native checks passed'
cat "$out/SHA256SUMS"
