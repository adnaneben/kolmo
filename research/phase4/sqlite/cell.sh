#!/bin/sh
# One CLI process only. Times and verification belong to the coordinator.
set -eu
if [ "$#" -lt 6 ] || [ "$#" -gt 8 ]; then
  echo "usage: cell.sh ARM THREADS -Ue|-U|-9e|-9 encode|decode SRC DST [BLOCK_MiB [CAP]]" >&2
  exit 2
fi
arm=$1; t=$2; level=$3; phase=$4; src=$5; dst=$6; block=${7-auto}; cap=${8-auto}
case "$t" in 1|4|10) ;; *) exit 2;; esac
case "$level" in -Ue|-U|-9e|-9) ;; *) exit 2;; esac
case "$block" in auto|0.00390625|0.0625|0.125) ;; *) exit 2;; esac
case "$cap" in auto|256M|512M) ;; *) exit 2;; esac
exe=candidate
case "$arm" in
  stock|stock-aa) exe=$arm; mask=0 ;;
  off) mask=0 ;;
  affine) mask=1 ;;
  float) mask=2 ;;
  text) mask=4 ;;
  float-text) mask=6 ;;
  predictors) mask=7 ;;
  stop) mask=8 ;;
  all) mask=15 ;;
  *) exit 2 ;;
esac
case "$phase" in
  encode) set -- "$level"
    if [ "$block" != auto ]; then set -- "$@" --block-size "$block"; fi ;;
  decode) set -- -d; mask=0 ;;
  *) exit 2 ;;
esac
if [ "$cap" != auto ]; then set -- "$@" -M "$cap"; fi
test -f "$src" && test ! -e "$dst" || exit 2
bin=$(cd "$(dirname "$0")" && pwd)/$exe
exec env -i PATH=/usr/bin:/bin P4_SQL_MASK="$mask" "$bin" "$@" "-T$t" -q -o "$dst" "$src"
