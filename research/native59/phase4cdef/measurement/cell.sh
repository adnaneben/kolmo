#!/bin/sh
set -eu
[ "$#" = 6 ] || { echo 'A|A2|G|H prep|check|run x4_enc|x4_dec PREFIX T RAW' >&2; exit 2; }
case "$1" in A|A2|G|H) ;; *) exit 2 ;; esac
case "$2" in
    prep) [ "$1" != A2 ] || exit 2 ;;
    check) ;;
    run) [ "${KOLMO_P4X_CLAUDE:-}" = 1 ] || exit 2 ;;
    *) exit 2 ;;
esac
dir=$(CDPATH='' cd "$(dirname "$0")" && pwd -P)
(cd "$dir" && cmp p4x-A p4x-A2 && shasum -a 256 -c binaries.sha256 >/dev/null)
bin=$dir/p4x-$1
shift
exec "$bin" "$@"
