#!/bin/sh
# Create a new package only. Does not schedule, time or modify any other package.
set -eu
case ${1:-} in /*) out=$1 ;; *) echo 'new absolute directory required' >&2; exit 2;; esac
cd "$(dirname "$0")/.."
: "${QUEUE_LOG:?set to the Mac queue log}"
idle() { tail -1 "$QUEUE_LOG" | grep -q ' end ' || exit 75; }
idle
test -z "$(git status --porcelain -- . ../phase3 ../../../src/algo)"
mkdir "$out"
export P4_FLAGS="-O3 -mcpu=native -ffp-contract=off -Wl,-dead_strip -lpthread -lm"
case ${2:-sparse} in
    sparse) ;;
    guarded) export P4_FLAGS="$P4_FLAGS -DP4_ORIGINAL_COPIES -DP4_KEEP_STATIC" ;;
    original) export P4_FLAGS="$P4_FLAGS -DP4_ORIGINAL_COPIES" ;;
    *) exit 2 ;;
esac
git rev-parse HEAD > "$out/p4-native.commit"
cp "$out/p4-native.commit" "$out/p4-native-aa.commit"
{
    cat "$out/p4-native.commit"
    "${CC:-cc}" --version
    echo "CC=${CC:-cc} P4_FLAGS=$P4_FLAGS"
    echo './build.sh p4-native queue/driver.c queue/stage.c inverse/pair.c'
    ./build.sh "$out/p4-native" queue/driver.c queue/stage.c inverse/pair.c
} > "$out/build.txt"
# Hash the actual transitive local includes using the same include search path.
d=../../../src/algo
"${CC:-cc}" -std=c11 -I. -I../phase3 -I.. -I"$d" -MM "$d/par.c" \
    ../phase3/chains/chains.c ../phase3/filters.c pipeline.c ../phase3/model/model.c \
    sort/sort.c inverse/inverse.c model/copies.c model/lagans.c ../rank.c ../compact.c \
    "$d/klzp/klzp.c" "$d/krange/krange.c" queue/driver.c queue/stage.c inverse/pair.c > "$out/deps.txt"
{ echo build.sh; echo queue/freeze.sh; echo queue/cell.sh; tr ' ' '\n' < "$out/deps.txt" | grep -E '\.[ch]$'; } |
    LC_ALL=C sort -u | while IFS= read -r src; do shasum -a 256 "$src" || exit 1; done > "$out/source.sha256"
shasum -a 256 -c "$out/source.sha256" >/dev/null
cp "$out/p4-native" "$out/p4-native-aa"
sha=$(shasum -a 256 < "$out/p4-native")
sed "s/@NATIVE_SHA256@/${sha%% *}/" queue/cell.sh > "$out/cell.sh"
chmod 555 "$out/p4-native" "$out/p4-native-aa" "$out/cell.sh"
(
    cd "$out"
    shasum -a 256 p4-native p4-native-aa cell.sh *.commit source.sha256 build.txt deps.txt > SHA256SUMS
    shasum -a 256 -c SHA256SUMS
    shasum -a 256 SHA256SUMS
)
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
idle
awk 'BEGIN {for(i=0; i<500; ++i) print "repeat " i " banana bandana"}' > "$tmp/raw"
for v in adaptive sampled striped compare; do
    "$out/cell.sh" native prep "${v}_enc" "$tmp/test" 1 "$tmp/raw"
    for a in native native-aa; do
        for op in enc dec; do "$out/cell.sh" "$a" check "${v}_$op" "$tmp/test" 1 "$tmp/raw"; done
    done
done
p=$tmp/banana
printf banana > "$p.raw"
cp "$p.raw" "$p.lzp"
printf annbaa > "$p.bwt"
printf 'n 6\nlz 6\nprimary 4\nhave_bwt 1\nrlog 1\nI 4\nI 6\nI 5\n' > "$p.meta"
for arm in native native-aa; do
    for op in sais_fwd sais_inv pair_inv; do "$out/cell.sh" "$arm" check "$op" "$p" 1 "$p.raw"; done
done
echo 'Untimed pipeline + transform checks passed'
