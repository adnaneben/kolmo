#!/bin/sh
# Native and scalar compatibility. An optional peer exchange directory
# from another OS/architecture is read only. Never run during timed jobs.
set -eu
cd "$(dirname "$0")"
idle() {
    if [ -n "${QUEUE_LOG:-}" ]; then
        tail -1 "$QUEUE_LOG" | grep -q ' end ' || { echo 'Queue active or unknown' >&2; exit 2; }
    fi
}
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
out=${1:-$tmp}
mkdir -p "$out"
for mode in native scalar; do
    idle
    flags=${P4_FLAGS:--O3 -ffp-contract=off}
    if [ "$mode" = scalar ]; then flags="$flags -DKLZP_NO_SIMD -DP4_SCALAR"; fi
    P4_FLAGS="$flags" ./build.sh "$tmp/$mode" exercise.c
    idle
    "$tmp/$mode" write "$out/$mode.n4"
done
cmp "$out/native.n4" "$out/scalar.n4"
for peer in "$out" "${2:-}"; do
    [ -n "$peer" ] || continue
    idle
    "$tmp/native" read "$peer/scalar.n4"
    idle
    "$tmp/scalar" read "$peer/native.n4"
done
