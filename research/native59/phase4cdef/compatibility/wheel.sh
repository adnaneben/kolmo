#!/bin/sh
# Build a local wheel from pinned main without network access, then inspect and run it.
set -eu
# Since 2026-12-16 this runs under the shared slot-and-log guard (devguard, finding B155-1);
# evidence committed before then was produced under phase4cdef/guard.py, which took no slot.
here=$(CDPATH= cd -- "$(dirname "$0")" && pwd)
if [ "${1:-}" != --guarded ]; then
    exec python3 -B "$here/../../devguard/devguard.py" nice -n 19 sh "$0" --guarded "$@"
fi
shift
root=$(git -C "$here" rev-parse --show-toplevel)
main=8e2d15029a09eebb9060f473a774c944774304c8
tmp=$(mktemp -d "${TMPDIR:-/tmp}/kolmo-wheel-audit.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
git -C "$root" archive "$main" bindings/python | tar xf - -C "$tmp"
mkdir "$tmp/dist" "$tmp/site"
SOURCE_DATE_EPOCH=$(git -C "$root" show -s --format=%ct "$main")
export SOURCE_DATE_EPOCH PYTHONHASHSEED=0
unset KOLMO_LIB
python3 -m pip wheel -q --no-deps --no-build-isolation -w "$tmp/dist" "$tmp/bindings/python" 1>&2
wheel=$(find "$tmp/dist" -type f -name '*.whl')
test -n "$wheel"
python3 -m pip install -q --no-deps --no-index --target "$tmp/site" "$wheel" 1>&2
python3 -B "$here/wheel_check.py" "$wheel" "$tmp/site" "$root" > "$tmp/wheel.tsv"
case "${1:-}" in
    save) cp "$tmp/wheel.tsv" "$here/wheel.tsv" ;;
    "") cmp "$tmp/wheel.tsv" "$here/wheel.tsv" ;;
    *) exit 2 ;;
esac
