#!/bin/sh
# Build the pinned Python sdist twice and compare archive and normalized payloads.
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
tmp=$(mktemp -d "${TMPDIR:-/tmp}/kolmo-sdist-audit.XXXXXXXX")
trap 'rm -rf "$tmp"' EXIT
SOURCE_DATE_EPOCH=$(git -C "$root" show -s --format=%ct "$main")
export SOURCE_DATE_EPOCH PYTHONHASHSEED=0
for label in first second; do
    mkdir "$tmp/$label" "$tmp/$label-dist"
    git -C "$root" archive "$main" bindings/python | tar xf - -C "$tmp/$label"
    (cd "$tmp/$label/bindings/python" && python3 setup.py -q sdist --dist-dir "$tmp/$label-dist" 1>&2)
    test "$label" = first || continue
    sleep 2
done
first=$(find "$tmp/first-dist" -type f -name '*.tar.gz')
second=$(find "$tmp/second-dist" -type f -name '*.tar.gz')
test -n "$first" && test -n "$second"
python3 -B "$here/sdist_check.py" "$first" "$second" > "$tmp/sdist.tsv"
case "${1:-}" in
    save) cp "$tmp/sdist.tsv" "$here/sdist.tsv" ;;
    "") cmp "$tmp/sdist.tsv" "$here/sdist.tsv" ;;
    *) exit 2 ;;
esac
