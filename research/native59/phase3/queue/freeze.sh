#!/bin/sh
# Darwin Mac queue. Build, freeze, and check only. No timed invocations.
set -eu
[ "$#" = 1 ] || { echo 'expected an absolute path for a new directory' >&2; exit 2; }
case $1 in /*) out=$1 ;; *) echo 'absolute path required' >&2; exit 2 ;; esac
mkdir "$out"
cd "$(dirname "$0")/.."
bin=$out/p3-native
export P3_FLAGS="-O3 -mcpu=native -ffp-contract=off -Wl,-dead_strip -lpthread -lm"
# Pin the source tree used by the experimental driver, including native helpers.
(
    find . -type f \( -name '*.c' -o -name '*.h' -o -name '*.sh' \)
    find ../ -maxdepth 1 -type f \( -name '*.c' -o -name '*.h' \)
    echo ../../../src/algo/par.c
    echo ../../../src/algo/par.h
    find ../../../src/algo/ksa ../../../src/algo/kbwt ../../../src/algo/klzp \
        ../../../src/algo/kqlfc ../../../src/algo/krange -type f \( -name '*.c' -o -name '*.h' \)
) | LC_ALL=C sort | while IFS= read -r src; do shasum -a 256 "$src"; done > "$out/source.sha256"
{
    git rev-parse HEAD
    "${CC:-cc}" --version
    echo "CC=${CC:-cc} P3_FLAGS=$P3_FLAGS"
    echo "./build.sh $bin $PWD/queue/driver.c" "$PWD/queue/stage.c"
    ./build.sh "$bin" "$PWD/queue/driver.c" "$PWD/queue/stage.c"
} > "$out/build.txt"
shasum -a 256 -c "$out/source.sha256" >/dev/null
cp "$bin" "$bin-aa"
sha=$(shasum -a 256 < "$bin")
sed "s/@NATIVE_SHA256@/${sha%% *}/" queue/cell.sh > "$out/cell.sh"
chmod 555 "$bin" "$bin-aa" "$out/cell.sh"
(
    cd "$out"
    shasum -a 256 p3-native p3-native-aa cell.sh source.sha256 build.txt > SHA256SUMS
    shasum -a 256 -c SHA256SUMS
    shasum -a 256 SHA256SUMS
)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
awk 'BEGIN {for (i=0; i<256; ++i) print "repeat " i " banana bandana"}' > "$tmp/raw"
for variant in mixed fast split sampled adaptive; do
    "$out/cell.sh" native prep "${variant}_enc" "$tmp/test" 1 "$tmp/raw"
    for arm in native native-aa; do
        for op in enc dec; do
            "$out/cell.sh" "$arm" check "${variant}_$op" "$tmp/test" 1 "$tmp/raw"
        done
    done
done
echo 'Untimed round trips and A/A checks passed'
p=$tmp/banana
printf banana > "$p.raw"
cp "$p.raw" "$p.lzp"
printf annbaa > "$p.bwt"
printf 'n 6\nlz 6\nprimary 4\nhave_bwt 1\nrlog 1\nI 4\nI 6\nI 5\n' > "$p.meta"
for arm in native native-aa; do
    for op in sais_fwd sais_inv; do
        "$out/cell.sh" "$arm" check "$op" "$p" 1 "$p.raw"
    done
done
