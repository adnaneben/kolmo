#!/bin/sh
# Frozen by build.sh. The queue runner supplies the prepared paths and owns scheduling.
set -eu
die() { echo "window2: $*" >&2; exit 2; }
[ "$#" = 6 ] || die 'expected ARM run|check sais_fwd|sais_inv PREFIX 1 RAW'
arm=$1
shift
case "$1" in run|check) ;; *) die 'bad mode' ;; esac
case "$2" in sais_fwd|sais_inv) ;; *) die 'bad stage' ;; esac
[ "$4" = 1 ] || die 'T1 only'
case "$arm" in
    native|native-aa)
        dir=$(CDPATH='' cd "$(dirname "$0")" && pwd -P)
        a=$dir/stage_bench-native
        b=$dir/stage_bench-native-aa
        expected=@NATIVE_SHA256@
        ;;
    ref|ref-aa)
        [ "$1" = run ] || die 'reference has no untimed check mode'
        : "${BASELINE_BIN:?set BASELINE_BIN to the frozen baseline bin directory}"
        a=$BASELINE_BIN/stage_bench-ref
        b=$BASELINE_BIN/stage_bench-aa
        expected=f59d27cffa8b4f13c58f0609721fa91a6a1270960af667bb06e1208df0ce99a7
        ;;
    *) die 'unknown arm' ;;
esac
cmp -s "$a" "$b" || die 'A/A copies missing or different'
case "$arm" in *-aa) exe=$b ;; *) exe=$a ;; esac
digest=$(shasum -a 256 < "$exe")
[ "${digest%% *}" = "$expected" ] || die 'wrong executable digest'
exec "$exe" "$@"
