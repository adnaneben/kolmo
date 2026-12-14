#!/bin/sh
# No scheduler or lock here. Timed opt-in belongs only in Claude's exclusive controller.
set -eu
[ "$#" = 6 ] || exit 2
case "$1" in A|A2|H|M|M2|C|C2) ;; *) exit 2 ;; esac
case "$2" in
    prep) case "$1" in *2) exit 2 ;; esac ;;
    check) ;;
    run) [ "${KOLMO_P4X_CLAUDE:-}" = 1 ] || exit 2 ;;
    *) exit 2 ;;
esac
dir=$(CDPATH='' cd "$(dirname "$0")" && pwd -P)
(cd "$dir" && cmp p4x-A p4x-A2 && cmp p4x-M p4x-M2 && cmp p4x-C p4x-C2 && shasum -a 256 -c binaries.sha256 >/dev/null)
bin=$dir/p4x-$1
shift
exec "$bin" "$@"
