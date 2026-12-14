#!/bin/sh
# Only the frozen copy contains a usable binary hash.
set -eu
[ "$#" = 6 ] || { echo 'expected ARM prep|check|run STAGE PREFIX T RAW' >&2; exit 2; }
case $1 in native|native-aa) ;; *) echo 'bad arm' >&2; exit 2 ;; esac
dir=$(CDPATH='' cd "$(dirname "$0")" && pwd -P)
bin=$dir/p4-$1
shift
cmp "$dir/p4-native" "$dir/p4-native-aa" >&2
sha=$(shasum -a 256 < "$bin")
[ "${sha%% *}" = '@NATIVE_SHA256@' ] || { echo 'incorrect binary digest' >&2; exit 2; }
exec "$bin" "$@"
