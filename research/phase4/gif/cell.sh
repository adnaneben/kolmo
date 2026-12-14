#!/bin/sh
# Single untimed process launcher for the timing coordinator. Runs only with explicit arguments.
set -eu
if [ "$#" != 6 ]; then
  echo "usage: cell.sh ARM THREADS -Ue|-U|-9e|-9 encode|decode SRC DST" >&2
  exit 2
fi
arm=$1; t=$2; level=$3; phase=$4; source=$5; dst=$6
case $t in 1|4|10) ;; *) exit 2;; esac
case $level in -Ue|-U|-9e|-9) ;; *) exit 2;; esac
case $arm in
  stock|stock-aa) exe=$arm; mode='' ;;
  off) exe=candidate; mode='' ;;
  seq|display|palette|motion|all) exe=candidate; mode=$arm ;;
  *) exit 2 ;;
esac
case $phase in
  encode) action=$level ;;
  decode) action=-d; mode='' ;;
  *) exit 2 ;;
esac
test -r "$source" && test ! -e "$dst" || exit 2
bin=$(cd "$(dirname "$0")" && pwd)/$exe
exec env -i PATH=/usr/bin:/bin KOLMO_P4_GIF="$mode" "$bin" "$action" "-T$t" -q -o "$dst" "$source"
