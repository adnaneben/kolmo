#!/bin/sh
# Build an isolated, pinned source export and CLI. Timestamps are never sampled.
set -eu
revision=8e2d15029a09eebb9060f473a774c944774304c8
here=$(CDPATH= cd "$(dirname "$0")" && pwd)
cd "$here/../../.."
mode=$1
log=$2
case "$mode" in
  baseline) defs='' ;;
  test) defs='-DP4_SQL_ABLATE' ;;
  0|1|2|4|6|7|8|15) defs="-DP4_SQL_MASK=$mode" ;;
  *) echo 'expected baseline, test or a mask' >&2; exit 2 ;;
esac
idle() {
  if ! tail -1 "$log" | grep -q ' end '; then
    echo 'Timing window in progress or unknown, pausing.' >&2
    exit 1
  fi
}
idle
mkdir -p build
dest=build/sql-$mode
mkdir "$dest"
git archive --format=tar "$revision" Makefile experimental.mk src tests fuzz/corpus/sqlite \
  FORMAT.md README.md docs/ACCEPTANCE.md docs/LEVELS.md bindings/python/native/src bindings/rust/native/src \
  > "$dest/source.tar"
tar -C "$dest" -xf "$dest/source.tar"
if [ "$mode" != baseline ]; then
  git apply --directory="$dest" "$here/experiment.patch"
  for lang in python rust; do
    for f in transforms/sqlite.c core/blocks.c core/compress.c; do
      cp "$dest/src/$f" "$dest/bindings/$lang/native/src/$f"
      cmp "$dest/src/$f" "$dest/bindings/$lang/native/src/$f"
    done
  done
fi
if [ "${3-}" = "--export-only" ]; then exit 0; fi
idle
cd "$dest"
flags="-O3 -mcpu=native $defs"
make -j1 CFLAGS="$flags" build/kolmo
{
  echo "$revision"
  echo "mode=$mode flags=$flags -ffp-contract=off"
  if [ "$mode" != baseline ]; then shasum -a 256 "$here/experiment.patch"; fi
  cc --version
} > build/kolmo.commit
(cd build && shasum -a 256 kolmo kolmo.commit > SHA256SUMS && shasum -a 256 -c SHA256SUMS)
